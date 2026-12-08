#pragma once

#include "ipc/packet.h"

#include <cstddef>
#include <cstdint>

namespace ipc {

class PacketGenerator {
public:
    // Первые 8 байт содержат seed в little-endian, поле crc покрывает весь data.
    static Packet        generate(std::uint64_t seed);
    static std::uint32_t crc32c  (const std::uint8_t* data, std::size_t size);
};

}
