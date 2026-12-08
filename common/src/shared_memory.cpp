#include "ipc/shared_memory.h"
#include "ipc/unique_fd.h"

#include <cerrno>
#include <fcntl.h>
#include <limits>
#include <stdexcept>
#include <sys/mman.h>
#include <sys/stat.h>
#include <system_error>
#include <unistd.h>
#include <utility>

namespace ipc {
SharedMemory SharedMemory::create(const std::string& name, std::size_t size) {
    return map(name, size, true);
}

SharedMemory SharedMemory::open(const std::string& name, std::size_t size) {
    return map(name, size, false);
}

SharedMemory SharedMemory::map(const std::string& name, std::size_t size, bool createNew) {
    if (name.size() < 2 || name.front() != '/' || name.find('/', 1) != std::string::npos ||
        name.find('\0') != std::string::npos) {
        throw std::invalid_argument("Expected a POSIX SHM name of the form /name");
    }
    if (size == 0 || size > static_cast<std::size_t>(std::numeric_limits<off_t>::max())) {
        throw std::invalid_argument("Invalid SHM size");
    }

    SharedMemory memory;
    memory._name = name;
    memory._size = size;
    int flags    = O_RDWR | O_CLOEXEC;

    if (createNew) {
        flags |= O_CREAT | O_EXCL;
    }

    // shm_open создаёт или открывает именованный объект общей памяти. O_EXCL защищает чужое имя.
    const UniqueFd fd{::shm_open(name.c_str(), flags, 0600)};

    if (fd.get() < 0) {
        throw std::system_error(errno, std::generic_category(), "shm_open");
    }
    memory._owner = createNew;

    const auto length = static_cast<off_t>(size);
    if (createNew) {
        int error;
        do {
            // posix_fallocate задаёт размер и резервирует место до подключения клиента.
            error = ::posix_fallocate(fd.get(), 0, length);
        } while (error == EINTR);
        if (error != 0) {
            throw std::system_error(error, std::generic_category(), "posix_fallocate");
        }
    } else {
        struct stat info{};
        // fstat читает фактический размер объекта по дескриптору.
        if (::fstat(fd.get(), &info) < 0) {
            throw std::system_error(errno, std::generic_category(), "fstat");
        }
        if (info.st_size != length) {
            throw std::invalid_argument("SHM size does not match the layout");
        }
    }

    // mmap отображает те же страницы в процесс. MAP_SHARED делает записи видимыми соседу.
    void* address = ::mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd.get(), 0);
    if (address == MAP_FAILED) {
        throw std::system_error(errno, std::generic_category(), "mmap");
    }
    memory._address = address;
    return memory;
}

SharedMemory::~SharedMemory() {
    // shm_unlink удаляет имя, а munmap снимает локальное отображение.
    if (_owner) {
        ::shm_unlink(_name.c_str());
    }
    if (_address) {
        ::munmap(_address, _size);
    }
}

void SharedMemory::swap(SharedMemory& other) noexcept {
    _name.swap(other._name);
    std::swap(_address, other._address);
    std::swap(_size, other._size);
    std::swap(_owner, other._owner);
}

SharedMemory::SharedMemory(SharedMemory&& other) noexcept {
    swap(other);
}

SharedMemory& SharedMemory::operator=(SharedMemory&& other) noexcept {
    SharedMemory incoming(std::move(other));
    swap(incoming);
    return *this;
}

void SharedMemory::publishAs(std::string name) {
    if (!_owner || name.size() < 2 || name.front() != '/' || name.find('/', 1) != std::string::npos ||
        name.find('\0') != std::string::npos) {
        throw std::invalid_argument("Invalid reception name");
    }
    // На Linux именованная SHM находится в /dev/shm. link атомарно публикует второе имя
    // уже готового объекта и возвращает EEXIST, если такой сервер уже запущен.
    if (::link(("/dev/shm" + _name).c_str(), ("/dev/shm" + name).c_str())) {
        throw std::system_error(errno, std::generic_category(), "publish reception");
    }
    if (::shm_unlink(_name.c_str())) {
        const int error = errno;
        ::shm_unlink(name.c_str());
        throw std::system_error(error, std::generic_category(), "unlink staging name");
    }
    _name.swap(name);
}

void SharedMemory::unlink() {
    if (!_owner) {
        return;
    }
    if (::shm_unlink(_name.c_str()) < 0 && errno != ENOENT) {
        throw std::system_error(errno, std::generic_category(), "shm_unlink");
    }
    _owner = false;
}

}
