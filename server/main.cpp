#include "ipc/process.h"
#include "server.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
std::uint32_t number(std::string_view text) {
    std::uint32_t value{};
    auto          result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
        throw std::invalid_argument("Expected an unsigned integer");
    }
    return value;
}
}

int main(int argc, char** argv) {
    try {
        ipc::ServerConfig config{1024, 64, ipc::ValidationMode::Memcmp, false};
        bool              thresholdSpecified = false;
        for (int i = 1; i < argc; ++i) {
            const std::string_view key = argv[i];
            if (key == "--help") {
                std::puts("Usage: server [--buffer-size PACKETS] [--wake-threshold SLOTS] "
                          "[--validation memcmp|crc32c] [--verbose]");
                return 0;
            }
            if (key == "--verbose") {
                config._verbose = true;
                continue;
            }
            if (++i == argc) {
                throw std::invalid_argument("Missing option value");
            }
            const std::string_view value = argv[i];
            if (key == "--buffer-size") {
                config._bufferSize = number(value);
            } else if (key == "--wake-threshold") {
                config._wakeThreshold = number(value);
                thresholdSpecified    = true;
            } else if (key == "--validation" && value == "memcmp") {
                config._validation = ipc::ValidationMode::Memcmp;
            } else if (key == "--validation" && value == "crc32c") {
                config._validation = ipc::ValidationMode::Crc32c;
            } else {
                throw std::invalid_argument("Unknown option or validation mode");
            }
        }
        const std::uint32_t capacity = config._bufferSize;
        if (!thresholdSpecified) {
            config._wakeThreshold = std::min(config._wakeThreshold, capacity);
        }
        if (!capacity || (capacity & (capacity - 1)) || capacity > (1u << 31) ||
            !config._wakeThreshold || config._wakeThreshold > capacity) {
            throw std::invalid_argument(
                "Capacity must be a power of two <= 2^31 and threshold in [1, capacity]");
        }
        ipc::installStopSignals();
        ipc::Server(config).run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "server: %s\n", e.what());
        return 1;
    }
}
