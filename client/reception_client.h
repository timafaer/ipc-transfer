#pragma once

#include "ipc/registration.h"
#include "ipc/shared_memory.h"
#include "ipc/unique_fd.h"

#include <cstdint>
#include <string>

namespace ipc {

class ReceptionClient {
public:
    ReceptionClient() = default;
    ~ReceptionClient();
    ReceptionClient(const ReceptionClient&)            = delete;
    ReceptionClient& operator=(const ReceptionClient&) = delete;

    void open(const std::string& name);
    // Клиент удерживает registrationMutex от отправки запроса до waitDone().
    RegistrationResponse registerClient(const RegistrationRequest& request);
    void                 acknowledge   (std::int32_t status);
    // После DONE сохраняет итог, сбрасывает поле в Pending и освобождает мьютекс.
    RegistrationResult waitDone    ();
    bool               serverExited() const;

private:
    void                 lockRegistration  ();
    void                 unlockRegistration();
    void                 publishRequest    (const RegistrationRequest& request);
    RegistrationResponse waitResponse      ();

private:
    SharedMemory     _memory;
    ReceptionLayout* _layout = nullptr;
    bool             _locked = false;
    UniqueFd         _server;
};

}
