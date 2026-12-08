#pragma once

#include "reception_server.h"
#include "server_config.h"
#include "session_manager.h"
#include "statistics.h"

#include <atomic>

namespace ipc {

class Server {
public:
    explicit Server(ServerConfig config);

    void run        ();
    void requestStop();

private:
    void start();
    void stop ();

private:
    ServerConfig      _config;
    SessionManager    _sessions;
    ReceptionServer   _reception;
    Statistics        _statistics;
    std::atomic<bool> _stopRequested{false};
};

}
