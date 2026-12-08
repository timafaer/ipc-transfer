#pragma once

#include <atomic>
#include <cstdint>
#include <time.h>

namespace ipc {

class Futex {
public:
    // timeout — относительное время ожидания, nullptr означает ожидание без срока.
    // После возврата вызывающий повторно проверяет условие, включая таймаут и EINTR.
    // false означает прерывание сигналом или таймаут.
    static bool wait(std::atomic<std::uint32_t>& word, std::uint32_t expected, const timespec* timeout);
    static void wake(std::atomic<std::uint32_t>& word, int count);
};

}
