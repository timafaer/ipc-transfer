#include "reception_server.h"
#include "ipc/process.h"
#include "session_manager.h"

#include <cerrno>
#include <cstdio>
#include <new>
#include <stdexcept>
#include <unistd.h>

namespace ipc {
using namespace std::chrono_literals;

namespace {
constexpr auto requestPollInterval = 200ms;
constexpr auto ackTimeout          = 5s;
}

ReceptionServer::ReceptionServer(SessionManager& sessions) : _sessions(sessions) {}

void ReceptionServer::start() {
    // getpid возвращает PID сервера; время запуска различает повторное использование PID.
    const pid_t pid = ::getpid();
    const auto  staging =
        "/ipc-init-" + std::to_string(pid) + "-" + std::to_string(processStartTime(pid));
    _memory = SharedMemory::create(staging, sizeof(ReceptionLayout));
    _layout = ::new (_memory.data()) ReceptionLayout{};
    initializeReception(*_layout);
    _memory.publishAs(receptionName());
    _worker = std::thread(&ReceptionServer::acceptLoop, this);
}

void ReceptionServer::requestStop() {
    _stopRequested.store(true);
}

void ReceptionServer::join() {
    if (_worker.joinable()) {
        _worker.join();
    }
}

std::optional<RegistrationRequest> ReceptionServer::waitRequest() {
    if (!waitSemaphore(_layout->_requestSem, requestPollInterval)) {
        return std::nullopt;
    }
    return _layout->_request;
}

void ReceptionServer::publishResponse(const RegistrationResponse& response) {
    _layout->_response = response;
    postSemaphore(_layout->_responseSem);
}

void ReceptionServer::recoverRegistration() {
    // У текущего клиента ещё может идти обработка таймаута. Семафоры можно очистить
    // только после освобождения мьютекса и выхода сервера из прежнего обмена.
    const timespec deadline = deadlineAfter(requestPollInterval);
    const int      error    = ::pthread_mutex_timedlock(&_layout->_registrationMutex, &deadline);
    if (error == ETIMEDOUT) {
        return;
    }
    if (error == EOWNERDEAD) {
        checkPthread(::pthread_mutex_consistent(&_layout->_registrationMutex), "mutex consistent");
    } else {
        checkPthread(error, "recovery lock");
    }
    try {
        for (sem_t* sem :
             {&_layout->_requestSem, &_layout->_responseSem, &_layout->_ackSem, &_layout->_doneSem}) {
            // Нулевой таймаут снимает оставшиеся уведомления без ожидания новых.
            while (waitSemaphore(*sem, 0ms)) {
            }
        }
        _layout->_request            = {};
        _layout->_response           = {};
        _layout->_ackStatus          = 0;
        _layout->_registrationResult = RegistrationResult::Pending;
        _layout->_broken.store(false);
    } catch (...) {
        ::pthread_mutex_unlock(&_layout->_registrationMutex);
        throw;
    }
    checkPthread(::pthread_mutex_unlock(&_layout->_registrationMutex), "recovery unlock");
}

void ReceptionServer::finish(RegistrationResult result) {
    _layout->_registrationResult = result;
    _layout->_response           = {};
    _layout->_ackStatus          = 0;
    postSemaphore(_layout->_doneSem);
}

void ReceptionServer::handleRegistration(const RegistrationRequest& request) {
    RegistrationResponse response{};
    try {
        response = _sessions.prepareSession(request);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "registration pid=%d: %s\n", request._pid, e.what());
        response._registrationId = request._registrationId;
        response._status         = -1;
    }
    publishResponse(response);
    const bool acknowledged = waitSemaphore(_layout->_ackSem, ackTimeout);
    bool workerStarted = false;
    if (response._status == 0) {
        if (acknowledged && _layout->_ackStatus == 0) {
            workerStarted = _sessions.startSession(response._sessionId);
        }
        if (!workerStarted && !_sessions.cancelPending(response._sessionId)) {
            throw std::runtime_error("Pending session rollback failed");
        }
    }
    if (!acknowledged) {
        std::fprintf(stderr, "registration pid=%d: ACK timed out\n", request._pid);
        _layout->_broken.store(true);
        return;
    }
    finish(workerStarted ? RegistrationResult::Success : RegistrationResult::Failed);
}

void ReceptionServer::acceptLoop() {
    try {
        while (!_stopRequested.load()) {
            if (_layout->_broken.load()) {
                recoverRegistration();
                continue;
            }
            std::optional<RegistrationRequest> request = waitRequest();
            if (!request) {
                continue;
            }
            handleRegistration(*request);
        }
    } catch (const std::exception& e) {
        // Стадия обмена неоднозначна. Главный поток остановит сервер и соберёт все сессии.
        std::fprintf(stderr, "reception: %s\n", e.what());
        _layout->_broken.store(true);
        _failed.store(true);
    }
}
}
