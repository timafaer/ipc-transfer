#pragma once

#include "client_stats.h"
#include "ipc/packet.h"
#include "ipc/ring_buffer.h"
#include "ipc/unique_fd.h"

#include <atomic>
#include <cstdint>
#include <thread>

namespace ipc {

enum class SessionState { Pending, Running, Stopping, Finished };

struct ClientSession {
    ClientSession(std::uint64_t id, std::uint64_t seed, UniqueFd pidfd, RingBuffer buffer);

    std::uint64_t _id;

    UniqueFd    _pidfd;
    RingBuffer  _buffer;
    Packet      _expected;
    ClientStats _stats;

    std::thread       _worker;
    SessionState      _state = SessionState::Pending;
    std::atomic<bool> _stopRequested{false};
};

}
