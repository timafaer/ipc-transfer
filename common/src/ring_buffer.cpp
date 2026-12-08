#include "ipc/ring_buffer.h"

#include "ipc/futex.h"

#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

namespace ipc {
namespace {

std::size_t ringSize(std::uint32_t capacity, std::uint32_t threshold) {
    if (capacity == 0 || (capacity & (capacity - 1)) != 0 || capacity > (1u << 31)) {
        throw std::invalid_argument("Ring capacity must be a power of two in [1, 2^31]");
    }
    if (threshold == 0 || threshold > capacity) {
        throw std::invalid_argument("Wake threshold must be in [1, capacity]");
    }
    if (capacity > (std::numeric_limits<std::size_t>::max() - sizeof(RingLayout)) / sizeof(Packet)) {
        throw std::length_error("Ring size exceeds the address space");
    }
    return sizeof(RingLayout) + static_cast<std::size_t>(capacity) * sizeof(Packet);
}

void wakeWaiter(std::atomic<std::uint32_t>& waiting) {
    if (waiting.exchange(0) == 1) {
        Futex::wake(waiting, 1);
    }
}

template <typename Ready>
bool waitUntil(RingLayout& ring, std::atomic<std::uint32_t>& waiting,
               const std::function<bool()>& cancelled, Ready ready) {
    constexpr timespec timeout{1, 0};
    while (ring._closed.load() == 0) {
        if (ready()) {
            return true;
        }
        waiting.store(1);
        try {
            // Повторная проверка после установки флага исключает потерю пробуждения.
            if (ring._closed.load() == 0 && !ready()) {
                if (!Futex::wait(waiting, 1, &timeout) && !ring._closed.load() && cancelled &&
                    cancelled()) {
                    waiting.store(0);
                    return false;
                }
            }
        } catch (...) {
            waiting.store(0);
            throw;
        }
        waiting.store(0);
    }
    return false;
}

}

RingBuffer::RingBuffer(SharedMemory memory, std::uint32_t capacity, std::uint32_t wakeThreshold)
    : _memory(std::move(memory)), _layout(static_cast<RingLayout*>(_memory.data())),
      _capacity(capacity), _wakeThreshold(wakeThreshold) {
    if (reinterpret_cast<std::uintptr_t>(_layout) % alignof(RingLayout) != 0) {
        throw std::runtime_error("SHM mapping does not satisfy RingLayout alignment");
    }
    auto* base = static_cast<std::byte*>(_memory.data());
    _slots     = reinterpret_cast<Packet*>(base + sizeof(RingLayout));
}

RingBuffer::RingBuffer(RingBuffer&& other) noexcept
    : _memory(std::move(other._memory)), _layout(std::exchange(other._layout, nullptr)),
      _slots(std::exchange(other._slots, nullptr)), _capacity(other._capacity),
      _wakeThreshold(other._wakeThreshold), _cancelled(std::move(other._cancelled)) {}

RingBuffer& RingBuffer::operator=(RingBuffer&& other) noexcept {
    if (this != &other) {
        _memory        = std::move(other._memory);
        _layout        = std::exchange(other._layout, nullptr);
        _slots         = std::exchange(other._slots, nullptr);
        _capacity      = other._capacity;
        _wakeThreshold = other._wakeThreshold;
        _cancelled     = std::move(other._cancelled);
    }
    return *this;
}

RingBuffer RingBuffer::create(const std::string& name, std::uint32_t capacity,
                              std::uint32_t wakeThreshold) {
    auto       memory = SharedMemory::create(name, ringSize(capacity, wakeThreshold));
    RingBuffer ring(std::move(memory), capacity, wakeThreshold);
    ring._layout = ::new (ring._layout) RingLayout{};
    ring._slots  = ::new (ring._slots) Packet[capacity];
    return ring;
}

RingBuffer RingBuffer::open(const std::string& name, std::uint32_t capacity,
                            std::uint32_t wakeThreshold) {
    auto memory = SharedMemory::open(name, ringSize(capacity, wakeThreshold));
    return RingBuffer(std::move(memory), capacity, wakeThreshold);
}

Packet* RingBuffer::slot(std::uint32_t counter) {
    return &_slots[counter & (_capacity - 1)];
}

bool RingBuffer::push(const Packet& packet) {
    if (_layout->_closed.load()) {
        return false;
    }
    const std::uint32_t head = _layout->_head.load();
    if (head - _layout->_tail.load() == _capacity && !waitWritable()) {
        return false;
    }

    *slot(head) = packet;
    _layout->_head.store(head + 1);
    if (_layout->_readerWaiting.load()) {
        wakeWaiter(_layout->_readerWaiting);
    }
    return true;
}

const Packet* RingBuffer::acquireRead() {
    const std::uint32_t tail = _layout->_tail.load();
    if (_layout->_head.load() == tail && !waitReadable()) {
        // Последняя публикация могла произойти перед закрытием, пока читатель спал.
        if (_layout->_head.load() == tail) {
            return nullptr;
        }
    }
    return slot(tail);
}

void RingBuffer::releaseRead() {
    const std::uint32_t nextTail = _layout->_tail.load() + 1;
    _layout->_tail.store(nextTail);
    if (_layout->_writerWaiting.load() &&
        _capacity - (_layout->_head.load() - nextTail) >= _wakeThreshold) {
        wakeWaiter(_layout->_writerWaiting);
    }
}

bool RingBuffer::waitReadable() {
    return waitUntil(*_layout, _layout->_readerWaiting, _cancelled,
                     [this] { return _layout->_head.load() != _layout->_tail.load(); });
}

bool RingBuffer::waitWritable() {
    return waitUntil(*_layout, _layout->_writerWaiting, _cancelled, [this] {
        const std::uint32_t used = _layout->_head.load() - _layout->_tail.load();
        return _capacity - used >= _wakeThreshold;
    });
}

void RingBuffer::setWaitCancellation(std::function<bool()> cancelled) {
    _cancelled = std::move(cancelled);
}

void RingBuffer::requestStop() {
    _layout->_closed.store(1);
    wakeWaiter(_layout->_readerWaiting);
    wakeWaiter(_layout->_writerWaiting);
}

void RingBuffer::unlink() {
    _memory.unlink();
}

}
