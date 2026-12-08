#pragma once
#include "ipc/cache_line_size.h"

#include <atomic>
#include <cstdint>

namespace ipc {

struct Totals {
    std::uint64_t _receivedPackets{};
    std::uint64_t _invalidPackets{};
};

struct StatsSnapshot {
    std::uint64_t _id;
    Totals        _totals;
};

struct alignas(cacheLineSize) ClientStats {
    std::atomic<std::uint64_t> _receivedPackets{0};
    std::atomic<std::uint64_t> _invalidPackets{0};

    Totals sample() const noexcept {
        return {_receivedPackets.load(std::memory_order_relaxed),
                _invalidPackets.load(std::memory_order_relaxed)};
    }
};

}
