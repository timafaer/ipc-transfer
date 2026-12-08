#include "statistics.h"
#include "session_manager.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <sstream>

namespace ipc {
namespace {
std::uint64_t bytesPerSecond(std::uint64_t packets, std::int64_t elapsed) {
    return static_cast<std::uint64_t>(packets * (sizeof(Packet) * 1.0e9 / elapsed));
}

void appendClientRates(std::ostream& out, const std::vector<StatsSnapshot>& clients,
                       std::map<std::uint64_t, std::uint64_t>& previousClients, std::int64_t elapsed) {
    std::map<std::uint64_t, std::uint64_t> current;
    std::uint64_t                          lowest  = UINT64_MAX;
    std::uint64_t                          highest = 0;
    for (const StatsSnapshot& client : clients) {
        const std::uint64_t speed =
            bytesPerSecond(client._totals._receivedPackets - previousClients[client._id], elapsed);
        out << " client_" << client._id << "_Bps=" << speed;
        lowest  = std::min(lowest, speed);
        highest = std::max(highest, speed);
        current.emplace(client._id, client._totals._receivedPackets);
    }
    out << " min_client_Bps=" << (current.empty() ? 0 : lowest) << " max_client_Bps=" << highest;
    previousClients.swap(current);
}
}

Statistics::Statistics(SessionManager& sessions, bool verbose)
    : _sessions(sessions), _verbose(verbose) {}

void Statistics::start() {
    _worker = std::thread(&Statistics::reportLoop, this);
}

void Statistics::requestStop() {
    {
        std::lock_guard lock(_mutex);
        _stopping = true;
    }
    _cv.notify_one();
}

void Statistics::join() {
    if (_worker.joinable()) {
        _worker.join();
    }
}

void Statistics::reportLoop() {
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;
    auto                                   lastTime = Clock::now();
    Totals                                 last     = _sessions.sampleTotals();
    std::map<std::uint64_t, std::uint64_t> previousClients;
    std::unique_lock                       lock(_mutex);
    while (!_cv.wait_until(lock, lastTime + 3s, [&] { return _stopping; })) {
        const auto          now   = Clock::now();
        const Totals        total = _sessions.sampleTotals();
        const std::uint64_t count = total._receivedPackets - last._receivedPackets;
        const auto          elapsed =
            std::chrono::duration_cast<std::chrono::nanoseconds>(now - lastTime).count();
        std::ostringstream out;
        out << "stats clients=" << _sessions.getClientCount() << " packets=" << count
            << " invalid=" << total._invalidPackets - last._invalidPackets << " elapsed_ns=" << elapsed
            << " bytes_per_second=" << bytesPerSecond(count, elapsed);
        if (_verbose) {
            appendClientRates(out, _sessions.sampleClients(), previousClients, elapsed);
        }
        std::puts(out.str().c_str());
        std::fflush(stdout);
        lastTime = now;
        last     = total;
    }
}
}
