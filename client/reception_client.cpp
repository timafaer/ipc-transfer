#include "reception_client.h"

#include "ipc/process.h"

#include <cerrno>
#include <stdexcept>
#include <thread>

namespace ipc {
using namespace std::chrono_literals;

namespace {
constexpr auto registrationQueueTimeout = 15s;
constexpr auto registrationLockInterval = 250ms;
constexpr auto serverReplyTimeout       = 8s;
}

void ReceptionClient::open(const std::string& name) {
    _memory = SharedMemory::open(name, sizeof(ReceptionLayout));
    _layout = static_cast<ReceptionLayout*>(_memory.data());
    _server = watchProcess(_layout->_serverPid, _layout->_serverStartTime);
}

bool ReceptionClient::serverExited() const {
    return processExited(_server.get());
}

void ReceptionClient::lockRegistration() {
    // pthread_mutex_timedlock захватывает общий мьютекс клиентов с ограничением по времени.
    const auto deadlineForQueue = std::chrono::steady_clock::now() + registrationQueueTimeout;
    for (;;) {
        if (std::chrono::steady_clock::now() >= deadlineForQueue) {
            throw std::runtime_error("Timed out waiting for the registration mutex");
        }
        if (serverExited() || stopSignalReceived()) {
            throw std::runtime_error("Registration unavailable");
        }
        if (_layout->_broken.load()) {
            std::this_thread::sleep_for(registrationLockInterval);
            continue;
        }
        const timespec deadline = deadlineAfter(registrationLockInterval);
        const int      error    = ::pthread_mutex_timedlock(&_layout->_registrationMutex, &deadline);
        if (error == ETIMEDOUT) {
            continue;
        }
        if (error == EOWNERDEAD) {
            // До сброса семафоров сервером новые запросы запрещены.
            _layout->_broken.store(true);
            checkPthread(::pthread_mutex_consistent(&_layout->_registrationMutex), "mutex consistent");
        } else {
            checkPthread(error, "registration lock");
        }
        _locked = true;
        if (_layout->_broken.load()) {
            unlockRegistration();
            continue;
        }
        return;
    }
}

void ReceptionClient::unlockRegistration() {
    // pthread_mutex_unlock разрешает следующему клиенту пользоваться полями ресепшена.
    checkPthread(::pthread_mutex_unlock(&_layout->_registrationMutex), "registration unlock");
    _locked = false;
}

ReceptionClient::~ReceptionClient() {
    if (_locked) {
        _layout->_broken.store(true);
        ::pthread_mutex_unlock(
            &_layout->_registrationMutex); // Отдаём мьютекс при выходе по исключению.
    }
}

void ReceptionClient::publishRequest(const RegistrationRequest& request) {
    _layout->_request = request;
    postSemaphore(_layout->_requestSem);
}

RegistrationResponse ReceptionClient::waitResponse() {
    if (!waitSemaphore(_layout->_responseSem, serverReplyTimeout)) {
        throw std::runtime_error("Registration response timed out");
    }
    return _layout->_response;
}

RegistrationResponse ReceptionClient::registerClient(const RegistrationRequest& request) {
    lockRegistration();
    publishRequest(request);
    return waitResponse();
}

void ReceptionClient::acknowledge(std::int32_t status) {
    _layout->_request   = {};
    _layout->_ackStatus = status;
    postSemaphore(_layout->_ackSem);
}

RegistrationResult ReceptionClient::waitDone() {
    if (!waitSemaphore(_layout->_doneSem, serverReplyTimeout)) {
        throw std::runtime_error("Registration DONE timed out");
    }
    const RegistrationResult result = _layout->_registrationResult;
    _layout->_registrationResult    = RegistrationResult::Pending;
    unlockRegistration();
    return result;
}
}
