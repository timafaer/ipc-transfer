#include "packet_validator.h"
#include "ipc/packet_generator.h"

#include <cstring>

namespace ipc {
bool PacketValidator::validateMemcmp(const Packet& packet, const Packet& expected) {
    return std::memcmp(&packet, &expected, sizeof(Packet)) == 0;
}

bool PacketValidator::validateCrc32c(const Packet& packet) {
    return PacketGenerator::crc32c(packet._data.data(), packet._data.size()) == packet._crc;
}
}
