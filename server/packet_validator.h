#pragma once

#include "ipc/packet.h"

namespace ipc {

class PacketValidator {
public:
    static bool validateMemcmp(const Packet& packet, const Packet& expected);
    static bool validateCrc32c(const Packet& packet);
};

}
