#include "ipc/unique_fd.h"
#include <unistd.h>
#include <utility>

namespace ipc {
UniqueFd::UniqueFd(int fd) noexcept : _fd(fd) {}

UniqueFd::~UniqueFd() {
    if (_fd >= 0) {
        ::close(_fd); // close возвращает дескриптор ядру.
    }
}

UniqueFd::UniqueFd(UniqueFd&& other) noexcept : _fd(std::exchange(other._fd, -1)) {}

UniqueFd& UniqueFd::operator=(UniqueFd&& other) noexcept {
    UniqueFd incoming(std::move(other));
    std::swap(_fd, incoming._fd);
    return *this;
}

int UniqueFd::get() const noexcept {
    return _fd;
}
}
