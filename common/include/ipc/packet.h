#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace ipc {

struct Packet {
    std::array<std::uint8_t, 1020> _data;
    std::uint32_t                  _crc;
};

static_assert(sizeof(Packet) == 1024);
static_assert(offsetof(Packet, _crc) == 1020);
static_assert(std::is_trivially_copyable_v<Packet>);

}
