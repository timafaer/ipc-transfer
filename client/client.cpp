#include "client.h"

#include "ipc/packet_generator.h"
#include "ipc/process.h"

#include <cstdio>
#include <stdexcept>
#include <unistd.h>

namespace ipc {
void Client::connect() {
    const pid_t         pid = ::getpid(); // getpid сообщает собственный PID для проверки на сервере.
    const std::uint64_t startTime = processStartTime(pid);
    _reception.open(receptionName());
    const std::uint64_t        registrationId = (startTime << 32) ^ static_cast<std::uint32_t>(pid);
    const RegistrationResponse response = _reception.registerClient({pid, startTime, registrationId});
    try {
        if (response._registrationId != registrationId || response._status != 0) {
            throw std::runtime_error("Server rejected registration");
        }
        _buffer.emplace(
            RingBuffer::open(response._shmName, response._capacity, response._wakeThreshold));
        _packet    = PacketGenerator::generate(response._seed);
        _sessionId = response._sessionId;
        _buffer->setWaitCancellation([this] {
            if (_reception.serverExited()) {
                throw std::runtime_error("Server exited during transfer");
            }
            return stopSignalReceived();
        });
    } catch (...) {
        _reception.acknowledge(-1);
        _reception.waitDone();
        throw;
    }
    _reception.acknowledge(0);
    if (_reception.waitDone() != RegistrationResult::Success) {
        throw std::runtime_error("Server could not start the session");
    }
}

void Client::sendLoop() {
    while (!stopSignalReceived() && _buffer->push(_packet)) {
        // Один и тот же пакет уже подготовлен. Отправляем со скоростью кольца.
    }
}

void Client::requestStop() {
    if (_buffer) {
        _buffer->requestStop();
    }
}

void Client::disconnect() {
    requestStop();
    _buffer.reset();
}

void Client::run() {
    connect();
    std::printf("connected session=%llu\n", static_cast<unsigned long long>(_sessionId));
    std::fflush(stdout);
    try {
        sendLoop();
    } catch (...) {
        disconnect();
        throw;
    }
    disconnect();
}
}
