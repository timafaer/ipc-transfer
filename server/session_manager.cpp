#include "session_manager.h"
#include "ipc/process.h"
#include "packet_validator.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <system_error>
#include <unistd.h>

namespace ipc {
namespace {
void stopRing(RingBuffer& buffer) {
    try {
        buffer.requestStop();
    } catch (const std::system_error& e) {
        // closed уже опубликован. Даже при ошибке wake спящий увидит его после таймаута.
        std::fprintf(stderr, "ring wake during shutdown: %s\n", e.what());
    }
}
}

SessionManager::SessionManager(const ServerConfig& config) : _config(config) {
    const pid_t pid = ::getpid(); // PID и время запуска отличают кольца разных запусков сервера.
    _ringPrefix =
        "/ipc-ring-" + std::to_string(pid) + "-" + std::to_string(processStartTime(pid)) + "-";
}

void SessionManager::start() {
    _cleanupWorker = std::thread(&SessionManager::processCleanupQueue, this);
}

SessionManager::SessionIterator SessionManager::findActive(std::uint64_t id) {
    return std::find_if(_activeSessions.begin(), _activeSessions.end(),
                        [id](const ClientSession& session) { return session._id == id; });
}

RegistrationResponse SessionManager::prepareSession(const RegistrationRequest& request) {
    // Запросы сериализованы ресепшеном. Выделение памяти выполняем вне _mutex.
    UniqueFd clientProcess = watchProcess(request._pid, request._startTime);
    const std::uint64_t id = _nextSessionId++;
    const std::string ringName = _ringPrefix + std::to_string(id);
    auto ring = RingBuffer::create(ringName, _config._bufferSize, _config._wakeThreshold);

    RegistrationResponse response{};
    response._registrationId = request._registrationId;
    response._sessionId      = id;
    response._seed           = id; // Уникален для каждой сессии данного сервера.
    response._capacity       = _config._bufferSize;
    response._wakeThreshold  = _config._wakeThreshold;
    ringName.copy(response._shmName, sizeof(response._shmName) - 1);

    std::lock_guard lock(_mutex);
    _activeSessions.emplace_back(id, response._seed, std::move(clientProcess), std::move(ring));
    return response;
}

bool SessionManager::startSession(std::uint64_t id) {
    using namespace std::chrono_literals;
    for (unsigned attempt = 1; attempt <= 3; ++attempt) {
        {
            std::lock_guard lock(_mutex);
            SessionIterator it = findActive(id);
            if (it == _activeSessions.end() || it->_state != SessionState::Pending) {
                return false;
            }
            // После ACK обе стороны сделали mmap. Теперь имя кольца можно удалить.
            it->_buffer.unlink();
            try {
                it->_worker = std::thread(&SessionManager::processClient, this, it);
                it->_state  = SessionState::Running;
                return true;
            } catch (const std::system_error& e) {
                if (attempt == 3) {
                    std::fprintf(stderr, "worker creation failed: %s\n", e.what());
                }
            }
        }
        if (attempt < 3) {
            std::this_thread::sleep_for(20ms);
        }
    }
    return false;
}

bool SessionManager::cancelPending(std::uint64_t id) {
    std::list<ClientSession> removed;
    std::lock_guard          lock(_mutex);
    SessionIterator          it = findActive(id);
    if (it == _activeSessions.end() || it->_state != SessionState::Pending) {
        return false;
    }
    it->_buffer.unlink();
    removed.splice(removed.end(), _activeSessions, it);
    return true;
}

void SessionManager::processClient(SessionIterator it) {
    ClientSession& session             = *it;
    const bool     compareWithExpected = _config._validation == ValidationMode::Memcmp;
    std::uint64_t  received            = 0;
    std::uint64_t  invalid             = 0;
    try {
        while (const Packet* packet = session._buffer.acquireRead()) {
            const bool valid = compareWithExpected
                                   ? PacketValidator::validateMemcmp(*packet, session._expected)
                                   : PacketValidator::validateCrc32c(*packet);
            if (!valid) {
                session._stats._invalidPackets.store(++invalid, std::memory_order_relaxed);
            }
            session._stats._receivedPackets.store(++received, std::memory_order_relaxed);
            // После публикации tail писатель может перезаписать этот слот.
            session._buffer.releaseRead();
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "session %llu: %s\n", static_cast<unsigned long long>(session._id),
                     e.what());
    }
    stopRing(session._buffer);
    onSessionFinished(it);
}

void SessionManager::onSessionFinished(SessionIterator it) {
    std::lock_guard lock(_mutex);
    if (it->_state == SessionState::Running) {
        _retiredSessions.splice(_retiredSessions.end(), _activeSessions, it);
    }
    it->_state = SessionState::Finished;
    _cleanupQueue.push(it);
    _cleanupCv.notify_one();
}

void SessionManager::processCleanupQueue() {
    for (;;) {
        SessionIterator session;
        {
            std::unique_lock lock(_mutex);
            _cleanupCv.wait(lock, [&] {
                return !_cleanupQueue.empty() ||
                       (_stopping && _retiredSessions.empty() && _activeSessions.empty());
            });
            if (_cleanupQueue.empty()) {
                return;
            }
            session = _cleanupQueue.front();
            _cleanupQueue.pop();
        }

        // Узел принадлежит списку _retiredSessions до конца join().
        session->_worker.join();

        // Перенос счётчиков и изъятие узла атомарны для статистики.
        // Локальный список освободит SHM и pidfd уже после выхода из блокировки.
        std::list<ClientSession> removed;
        {
            std::lock_guard lock(_mutex);
            const Totals totals = session->_stats.sample();
            _retiredTotals._receivedPackets += totals._receivedPackets;
            _retiredTotals._invalidPackets += totals._invalidPackets;
            removed.splice(removed.end(), _retiredSessions, session);
        }
    }
}

void SessionManager::requestStop(std::uint64_t id) {
    std::lock_guard lock(_mutex);
    SessionIterator it = findActive(id);
    if (it == _activeSessions.end() || it->_state != SessionState::Running) {
        return;
    }
    stopRunningSession(it);
}

// Вызывается под мьютексом реестра только для работающей сессии.
void SessionManager::stopRunningSession(SessionIterator it) {
    it->_state = SessionState::Stopping;
    it->_stopRequested.store(true);
    _retiredSessions.splice(_retiredSessions.end(), _activeSessions, it);
    stopRing(it->_buffer);
}

void SessionManager::stopAll() {
    // Ресепшен уже завершён. Список не пополняется, но воркеры ещё могут завершаться.
    {
        std::lock_guard lock(_mutex);
        for (auto it = _activeSessions.begin(); it != _activeSessions.end();) {
            SessionIterator current = it++;
            if (current->_state == SessionState::Pending) {
                _activeSessions.erase(current);
                continue;
            }
            stopRunningSession(current);
        }
        _stopping = true;
    }
    _cleanupCv.notify_one();
    if (_cleanupWorker.joinable()) {
        _cleanupWorker.join();
    }
}

std::size_t SessionManager::getClientCount() const {
    std::lock_guard lock(_mutex);
    return std::count_if(
        _activeSessions.begin(), _activeSessions.end(),
        [](const ClientSession& session) { return session._state == SessionState::Running; });
}

StatsSnapshot SessionManager::getClientStats(std::uint64_t id) const {
    std::lock_guard lock(_mutex);
    for (const auto* list : {&_activeSessions, &_retiredSessions}) {
        for (const ClientSession& session : *list) {
            if (session._id == id) {
                return {session._id, session._stats.sample()};
            }
        }
    }
    throw std::out_of_range("Unknown session");
}

Totals SessionManager::sampleTotals() const {
    std::lock_guard lock(_mutex);
    Totals          sum = _retiredTotals;
    for (const auto* list : {&_activeSessions, &_retiredSessions}) {
        for (const ClientSession& session : *list) {
            const Totals current = session._stats.sample();
            sum._receivedPackets += current._receivedPackets;
            sum._invalidPackets += current._invalidPackets;
        }
    }
    return sum;
}

std::vector<StatsSnapshot> SessionManager::sampleClients() const {
    std::lock_guard            lock(_mutex);
    std::vector<StatsSnapshot> result;
    for (const ClientSession& session : _activeSessions) {
        if (session._state == SessionState::Running) {
            result.push_back({session._id, session._stats.sample()});
        }
    }
    return result;
}
}
