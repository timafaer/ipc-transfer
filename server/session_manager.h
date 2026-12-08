#pragma once

#include "client_session.h"
#include "client_stats.h"
#include "ipc/registration.h"
#include "server_config.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <list>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace ipc {

class SessionManager {
public:
    explicit SessionManager(const ServerConfig& config);

    void start  ();
    void stopAll();

    // После успешного ACK допускается до трёх попыток создать воркер.
    RegistrationResponse prepareSession(const RegistrationRequest& request);
    bool                 startSession  (std::uint64_t id);
    bool                 cancelPending (std::uint64_t id);
    void                 requestStop   (std::uint64_t id);

    std::size_t                getClientCount() const;
    StatsSnapshot              getClientStats(std::uint64_t id) const;
    Totals                     sampleTotals  () const;
    std::vector<StatsSnapshot> sampleClients () const;

private:
    using SessionIterator = std::list<ClientSession>::iterator;
    SessionIterator findActive(std::uint64_t id);

    void stopRunningSession (SessionIterator it);
    void processClient      (SessionIterator it);
    void onSessionFinished  (SessionIterator it);
    void processCleanupQueue();

private:
    const ServerConfig&      _config;
    std::list<ClientSession> _activeSessions;
    std::list<ClientSession> _retiredSessions;
    // Итераторы остаются действительными при splice между списками.
    std::queue<SessionIterator> _cleanupQueue;

    mutable std::mutex      _mutex;
    std::condition_variable _cleanupCv;
    std::thread             _cleanupWorker;
    Totals                  _retiredTotals{};

    std::uint64_t _nextSessionId = 1;
    std::string   _ringPrefix;
    bool          _stopping = false;
};

}
