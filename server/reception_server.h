#pragma once

#include "ipc/registration.h"
#include "ipc/shared_memory.h"

#include <atomic>
#include <cstdint>
#include <optional>
#include <thread>

namespace ipc {

class SessionManager;

class ReceptionServer {
public:
    explicit ReceptionServer(SessionManager& sessions);

    void start      ();
    void requestStop();
    void join       ();

    bool failed() const {
        return _failed.load();
    }

private:
    void                               acceptLoop        ();
    void                               handleRegistration(const RegistrationRequest& request);
    std::optional<RegistrationRequest> waitRequest       ();
    void                               publishResponse   (const RegistrationResponse& response);
    void                               recoverRegistration           ();
    void                               finish            (RegistrationResult result);

private:
    SharedMemory     _memory;
    ReceptionLayout* _layout = nullptr;
    SessionManager&  _sessions;
    std::thread      _worker;

    std::atomic<bool> _stopRequested{false};
    std::atomic<bool> _failed{false};
};

}
