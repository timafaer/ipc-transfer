#include "ipc/registration.h"
#include "ipc/process.h"
#include <cerrno>
#include <cstdlib>
#include <system_error>
#include <time.h>
#include <unistd.h>

namespace ipc {
std::string receptionName() {
    const char* custom = std::getenv("IPC_TRANSFER_NAME");
    if (custom) {
        return custom;
    }
    // getuid возвращает пользователя процесса. У каждого пользователя свой ресепшен.
    return "/ipc-transfer-" + std::to_string(::getuid());
}

void checkPthread(int error, const char* operation) {
    // pthread-функции возвращают сам код ошибки, в отличие от функций, использующих errno.
    if (error) {
        throw std::system_error(error, std::generic_category(), operation);
    }
}

timespec deadlineAfter(std::chrono::milliseconds timeout) {
    timespec end{};
    // clock_gettime читает часы CLOCK_REALTIME: именно их требует sem_timedwait.
    if (::clock_gettime(CLOCK_REALTIME, &end)) {
        throw std::system_error(errno, std::generic_category(), "clock_gettime");
    }
    end.tv_sec += timeout.count() / 1000;
    end.tv_nsec += (timeout.count() % 1000) * 1000000L;
    end.tv_sec += end.tv_nsec / 1000000000L;
    end.tv_nsec %= 1000000000L;
    return end;
}

void postSemaphore(sem_t& sem) {
    // sem_post добавляет одно уведомление и будит ожидающего, если он уже уснул.
    if (::sem_post(&sem)) {
        throw std::system_error(errno, std::generic_category(), "sem_post");
    }
}

bool waitSemaphore(sem_t& sem, std::chrono::milliseconds timeout) {
    const timespec end = deadlineAfter(timeout);
    // sem_timedwait забирает одно уведомление. Сигнал может прервать ожидание раньше срока.
    while (::sem_timedwait(&sem, &end)) {
        if (errno == ETIMEDOUT) {
            return false;
        }
        if (errno != EINTR) {
            throw std::system_error(errno, std::generic_category(), "sem_timedwait");
        }
    }
    return true;
}

void initializeReception(ReceptionLayout& r) {
    r._serverPid       = ::getpid(); // getpid возвращает PID вызывающего процесса.
    r._serverStartTime = processStartTime(r._serverPid);
    pthread_mutexattr_t attr;
    checkPthread(::pthread_mutexattr_init(&attr), "mutexattr_init"); // Создаём настройки мьютекса.
    try {
        // Разрешаем разным процессам работать с одним мьютексом в общей памяти.
        checkPthread(::pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED),
                     "mutexattr_setpshared");
        // robust позволяет следующему владельцу узнать о смерти предыдущего.
        checkPthread(::pthread_mutexattr_setrobust(&attr, PTHREAD_MUTEX_ROBUST), "mutexattr_setrobust");
        checkPthread(::pthread_mutex_init(&r._registrationMutex, &attr),
                     "mutex_init"); // Создаём мьютекс в SHM.
    } catch (...) {
        ::pthread_mutexattr_destroy(&attr); // Освобождаем локальные настройки.
        throw;
    }
    ::pthread_mutexattr_destroy(&attr);
    for (auto* sem : {&r._requestSem, &r._responseSem, &r._ackSem, &r._doneSem}) {
        // sem_init создаёт межпроцессный семафор (1), изначально без уведомлений (0).
        if (::sem_init(sem, 1, 0)) {
            throw std::system_error(errno, std::generic_category(), "sem_init");
        }
    }
}
}
