#include "ipc/futex.h"

#include <cerrno>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <system_error>
#include <unistd.h>

namespace ipc {

bool Futex::wait(std::atomic<std::uint32_t>& word, std::uint32_t expected, const timespec* timeout) {
    // Linux FUTEX_WAIT засыпает только если значение по адресу ещё равно expected.
    if (::syscall(SYS_futex, &word, FUTEX_WAIT, expected, timeout, nullptr, 0) < 0) {
        const int error = errno;
        if (error == EINTR || error == ETIMEDOUT) {
            return false;
        }
        if (error != EAGAIN) {
            throw std::system_error(error, std::generic_category(), "FUTEX_WAIT");
        }
    }
    return true;
}

void Futex::wake(std::atomic<std::uint32_t>& word, int count) {
    // Linux FUTEX_WAKE будит до count ожидающих на этом слове общей памяти.
    if (::syscall(SYS_futex, &word, FUTEX_WAKE, count, nullptr, nullptr, 0) < 0) {
        throw std::system_error(errno, std::generic_category(), "FUTEX_WAKE");
    }
}

}
