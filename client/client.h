#pragma once

#include "ipc/packet.h"
#include "ipc/ring_buffer.h"
#include "reception_client.h"

#include <cstdint>
#include <optional>
#include <sys/types.h>

namespace ipc {

class Client {
public:
    void run        ();
    void requestStop();

private:
    void connect   ();
    void sendLoop  ();
    void disconnect();

private:
    ReceptionClient           _reception;
    std::optional<RingBuffer> _buffer;

    Packet        _packet{};
    std::uint64_t _sessionId{};
};

}
