#pragma once
#include "ipc/unique_fd.h"
#include <cstdint>
#include <sys/types.h>

namespace ipc {
std::uint64_t processStartTime(pid_t pid);
UniqueFd      watchProcess(pid_t pid, std::uint64_t startTime);
bool          processExited(int pidfd);
void          installStopSignals();
bool          stopSignalReceived();
}
