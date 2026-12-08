#pragma once

namespace ipc {

// Единственный владелец файлового дескриптора Linux. Значение -1 означает «пусто».
class UniqueFd {
public:
    UniqueFd() = default;
    explicit UniqueFd(int fd) noexcept;
    ~UniqueFd();
    UniqueFd(const UniqueFd&)            = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;
    UniqueFd(UniqueFd&& other) noexcept;
    UniqueFd& operator=(UniqueFd&& other) noexcept;

    int get() const noexcept;

private:
    int _fd = -1;
};

}
