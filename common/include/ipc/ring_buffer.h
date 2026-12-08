#pragma once

#include "ipc/packet.h"
#include "ipc/ring_layout.h"
#include "ipc/shared_memory.h"

#include <cstdint>
#include <functional>
#include <string>

namespace ipc {

// Одна сессия связывает одного писателя и одного читателя.
class RingBuffer {
public:
    RingBuffer(const RingBuffer&)            = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;
    RingBuffer(RingBuffer&& other) noexcept;
    RingBuffer& operator=(RingBuffer&& other) noexcept;

    static RingBuffer create(const std::string& name, std::uint32_t capacity,
                             std::uint32_t wakeThreshold);
    static RingBuffer open(const std::string& name, std::uint32_t capacity,
                           std::uint32_t wakeThreshold);
    // После остановки push возвращает false. Читатель забирает опубликованные пакеты до конца.
    // Запущенная до остановки операция может завершиться.
    bool push(const Packet& packet);
    // На каждый успешный acquireRead нужен один releaseRead после проверки пакета.
    const Packet* acquireRead();
    void          releaseRead();
    void          requestStop();
    // Проверяется только при сигнале или таймауте сна на futex.
    void setWaitCancellation(std::function<bool()> cancelled);
    // Создатель может явно удалить имя и проверить результат отката.
    void unlink();

private:
    RingBuffer(SharedMemory memory, std::uint32_t capacity, std::uint32_t wakeThreshold);
    bool    waitReadable();
    bool    waitWritable();
    Packet* slot        (std::uint32_t counter);

private:
    SharedMemory  _memory;
    RingLayout*   _layout;
    Packet*       _slots;
    std::uint32_t _capacity;
    std::uint32_t _wakeThreshold;

    std::function<bool()> _cancelled;
};

}
