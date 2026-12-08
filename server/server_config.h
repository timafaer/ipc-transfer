#pragma once

#include <cstdint>

namespace ipc {

enum class ValidationMode { Memcmp, Crc32c };

struct ServerConfig {
    // Ёмкость в пакетах, степень двойки. Порог задаётся в свободных слотах.
    std::uint32_t  _bufferSize;
    std::uint32_t  _wakeThreshold;
    ValidationMode _validation;
    bool           _verbose;
};

}
