#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <pthread.h>
#include <semaphore.h>
#include <string>
#include <sys/types.h>

namespace ipc {

enum class RegistrationResult : std::int32_t { Pending, Success, Failed };

struct RegistrationRequest {
    pid_t         _pid;
    std::uint64_t _startTime;
    std::uint64_t _registrationId;
};

struct RegistrationResponse {
    std::uint64_t _registrationId;
    std::uint64_t _sessionId;
    std::int32_t  _status;
    char          _shmName[128];
    std::uint32_t _capacity;
    std::uint32_t _wakeThreshold;
    std::uint64_t _seed;
};

// Сервер инициализирует мьютекс и четыре семафора в SHM до первого подключения.
struct ReceptionLayout {
    pid_t                _serverPid;
    std::uint64_t        _serverStartTime;
    std::atomic<bool>    _broken{false};
    pthread_mutex_t      _registrationMutex;
    sem_t                _requestSem;
    sem_t                _responseSem;
    sem_t                _ackSem;
    sem_t                _doneSem;
    RegistrationRequest  _request;
    RegistrationResponse _response;
    std::int32_t         _ackStatus;
    // Сервер публикует итог до DONE, клиент сбрасывает его до unlock.
    RegistrationResult _registrationResult = RegistrationResult::Pending;
};

std::string receptionName();
void        postSemaphore(sem_t& semaphore);
bool        waitSemaphore(sem_t& semaphore, std::chrono::milliseconds timeout);
timespec    deadlineAfter(std::chrono::milliseconds timeout);
void        checkPthread(int error, const char* operation);
void        initializeReception(ReceptionLayout& layout);

}
