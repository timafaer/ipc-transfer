#include "ipc/process.h"
#include <atomic>
#include <cerrno>
#include <csignal>
#include <fstream>
#include <poll.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/syscall.h>
#include <system_error>
#include <unistd.h>

namespace ipc {
namespace {
std::atomic<bool> stopRequested{false};
static_assert(std::atomic<bool>::is_always_lock_free);

void handleStopSignal(int) {
    stopRequested.store(true, std::memory_order_relaxed);
}
}

void installStopSignals() {
    struct sigaction action{};
    action.sa_handler = handleStopSignal;
    ::sigemptyset(&action.sa_mask); // Во время обработчика дополнительные сигналы не блокируем.
    // sigaction устанавливает обработчик Ctrl+C и запроса на завершение от kill.
    for (const int signal : {SIGINT, SIGTERM}) {
        if (::sigaction(signal, &action, nullptr) == -1) {
            throw std::system_error(errno, std::generic_category(), "sigaction");
        }
    }
}

bool stopSignalReceived() {
    return stopRequested.load(std::memory_order_relaxed);
}

std::uint64_t processStartTime(pid_t pid) {
    std::ifstream file("/proc/" + std::to_string(pid) + "/stat");
    std::string record;
    // Имя процесса в скобках может содержать пробелы, ')' и перевод строки.
    // Читаем запись целиком, за последней ')' начинаются поля с третьего.
    if (!std::getline(file, record, '\0')) {
        throw std::runtime_error("Cannot read process identity from /proc");
    }
    const std::size_t nameEnd = record.rfind(')');
    if (nameEnd == std::string::npos) {
        throw std::runtime_error("Missing process name in /proc stat");
    }

    std::istringstream fields(record.substr(nameEnd + 1));
    std::string        skipped;
    constexpr int      startTimeField = 22;
    for (int field = 3; field < startTimeField; ++field) {
        fields >> skipped;
    }

    std::uint64_t ticks;
    if (!(fields >> ticks)) {
        throw std::runtime_error("Missing startTime in /proc");
    }
    return ticks;
}

bool processExited(int pidfd) {
    pollfd event{pidfd, POLLIN, 0};
    // poll с таймаутом 0 проверяет, сообщил ли Linux о завершении процесса.
    int result;
    do {
        result = ::poll(&event, 1, 0);
    } while (result < 0 && errno == EINTR);
    if (result < 0) {
        throw std::system_error(errno, std::generic_category(), "poll pidfd");
    }
    return result > 0;
}

UniqueFd watchProcess(pid_t pid, std::uint64_t startTime) {
    if (pid <= 0) {
        throw std::invalid_argument("Invalid PID");
    }
    // Linux pidfd_open привязывает дескриптор к конкретному процессу, даже если PID переиспользуют.
    UniqueFd fd(static_cast<int>(::syscall(SYS_pidfd_open, pid, 0)));
    if (fd.get() < 0) {
        throw std::system_error(errno, std::generic_category(), "pidfd_open");
    }
    if (processStartTime(pid) != startTime || processExited(fd.get())) {
        throw std::runtime_error("Peer exited or PID was reused");
    }

    return fd;
}
}
