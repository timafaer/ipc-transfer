#include "client.h"
#include "ipc/process.h"

#include <cstdio>
#include <string_view>

int main(int argc, char** argv) {
    if (argc != 1) {
        std::puts("Usage: client   (IPC_TRANSFER_NAME selects the server)");
        return argc == 2 && std::string_view(argv[1]) == "--help" ? 0 : 1;
    }
    try {
        ipc::installStopSignals();
        ipc::Client{}.run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "client: %s\n", e.what());
        return 1;
    }
}
