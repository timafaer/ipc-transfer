#include "server.h"
#include "ipc/process.h"

#include <chrono>
#include <cstdio>
#include <stdexcept>

namespace ipc {
Server::Server(ServerConfig config)
    : _config(config), _sessions(_config), _reception(_sessions),
      _statistics(_sessions, _config._verbose) {}

void Server::start() {
    _sessions.start();
    _statistics.start();
    _reception.start();
    std::printf("ready name=%s capacity=%u threshold=%u\n", receptionName().c_str(),
                _config._bufferSize, _config._wakeThreshold);
    std::fflush(stdout);
}

void Server::requestStop() {
    _stopRequested.store(true);
}

void Server::stop() {
    _reception.requestStop();
    _reception.join();
    _sessions.stopAll();
    _statistics.requestStop();
    _statistics.join();
}

void Server::run() {
    try {
        start();
        while (!_stopRequested.load() && !stopSignalReceived() && !_reception.failed()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    } catch (...) {
        stop();
        throw;
    }
    stop();
    if (_reception.failed()) {
        throw std::runtime_error("Server stopped after registration failure");
    }
}
}
