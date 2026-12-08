#pragma once

#include "ipc/cache_line_size.h"
#include "ipc/packet.h"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace ipc {

// Непосредственно за заголовком в SHM размещаются capacity объектов Packet.
struct RingLayout {
    alignas(cacheLineSize) std::atomic<std::uint32_t> _head{0};
    alignas(cacheLineSize) std::atomic<std::uint32_t> _tail{0};
    alignas(cacheLineSize) std::atomic<std::uint32_t> _readerWaiting{0};
    std::atomic<std::uint32_t> _writerWaiting{0};
    std::atomic<std::uint32_t> _closed{0};
};

static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(sizeof(std::atomic<std::uint32_t>) == 4);
static_assert(alignof(std::atomic<std::uint32_t>) >= 4);
static_assert(cacheLineSize >= alignof(std::atomic<std::uint32_t>));
static_assert(offsetof(RingLayout, _tail) - offsetof(RingLayout, _head) >= cacheLineSize);
static_assert(sizeof(RingLayout) % alignof(Packet) == 0);

}
