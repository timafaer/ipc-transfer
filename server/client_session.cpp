#include "client_session.h"
#include "ipc/packet_generator.h"
#include "ipc/process.h"

#include <utility>

namespace ipc {
ClientSession::ClientSession(std::uint64_t id, std::uint64_t seed, UniqueFd pidfd, RingBuffer buffer)
    : _id(id), _pidfd(std::move(pidfd)), _buffer(std::move(buffer)),
      _expected(PacketGenerator::generate(seed)) {
    _buffer.setWaitCancellation(
        [this] { return _stopRequested.load() || processExited(_pidfd.get()); });
}
}
