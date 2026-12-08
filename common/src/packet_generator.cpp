#include "ipc/packet_generator.h"

#include <array>
#include <cstring>
#include <random>

#ifdef IPC_HAVE_SSE42_CRC32C
#include <nmmintrin.h>
#endif

namespace ipc {
namespace {

constexpr std::array<std::uint32_t, 256> makeCrcTable() {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < table.size(); ++i) {
        std::uint32_t crc = i;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1u) ? 0x82f63b78u : 0u);
        }
        table[i] = crc;
    }
    return table;
}

std::uint32_t crcSoftware(const std::uint8_t* data, std::size_t size) {
    static constexpr auto table = makeCrcTable();
    std::uint32_t         crc   = 0xffffffffu;
    for (std::size_t i = 0; i < size; ++i) {
        crc = (crc >> 8) ^ table[(crc ^ data[i]) & 0xffu];
    }
    return ~crc;
}

#ifdef IPC_HAVE_SSE42_CRC32C
__attribute__((target("sse4.2"))) std::uint32_t crcHardware(const std::uint8_t* data,
                                                            std::size_t         size) {
    std::uint64_t crc = 0xffffffffu;
    while (size >= sizeof(std::uint64_t)) {
        std::uint64_t word;
        std::memcpy(&word, data, sizeof(word));
        crc = _mm_crc32_u64(crc, word);
        data += sizeof(word);
        size -= sizeof(word);
    }
    auto tail = static_cast<std::uint32_t>(crc);
    for (std::size_t i = 0; i < size; ++i) {
        tail = _mm_crc32_u8(tail, data[i]);
    }
    return ~tail;
}
#endif

}

Packet PacketGenerator::generate(std::uint64_t seed) {
    Packet          packet;
    std::mt19937_64 random(seed);
    std::uint64_t   word = seed;
    for (std::size_t i = 0; i < packet._data.size(); ++i) {
        if (i != 0 && i % sizeof(word) == 0) {
            word = random();
        }
        packet._data[i] = static_cast<std::uint8_t>(word);
        word >>= 8;
    }
    packet._crc = crc32c(packet._data.data(), packet._data.size());
    return packet;
}

std::uint32_t PacketGenerator::crc32c(const std::uint8_t* data, std::size_t size) {
#ifdef IPC_HAVE_SSE42_CRC32C
    static const auto calculate = __builtin_cpu_supports("sse4.2") ? crcHardware : crcSoftware;
    return calculate(data, size);
#else
    return crcSoftware(data, size);
#endif
}

}
