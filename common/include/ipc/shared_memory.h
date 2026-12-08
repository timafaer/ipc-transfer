#pragma once

#include <cstddef>
#include <string>

namespace ipc {

class SharedMemory {
public:
    SharedMemory() = default;
    ~SharedMemory();
    SharedMemory(const SharedMemory&)            = delete;
    SharedMemory& operator=(const SharedMemory&) = delete;
    SharedMemory(SharedMemory&& other) noexcept;
    SharedMemory& operator=(SharedMemory&& other) noexcept;

    static SharedMemory create(const std::string& name, std::size_t size);
    static SharedMemory open  (const std::string& name, std::size_t size);

    void* data() noexcept {
        return _address;
    }

    // Удаляет имя, принадлежащее создателю. Отображение живёт до деструктора.
    void unlink   ();
    void publishAs(std::string name);

private:
    static SharedMemory map (const std::string& name, std::size_t size, bool createNew);
    void                swap(SharedMemory& other) noexcept;

private:
    std::string _name;
    void*       _address = nullptr;
    std::size_t _size    = 0;
    bool        _owner   = false;
};

}
