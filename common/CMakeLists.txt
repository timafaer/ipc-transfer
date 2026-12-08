if(NOT DEFINED IPC_CACHE_LINE_SIZE AND NOT CMAKE_CROSSCOMPILING)
    execute_process(
        COMMAND getconf LEVEL1_DCACHE_LINESIZE
        OUTPUT_VARIABLE IPC_CACHE_LINE_SIZE
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )
endif()
if(NOT IPC_CACHE_LINE_SIZE MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "Set -DIPC_CACHE_LINE_SIZE to the target L1 data cache line size in bytes.")
endif()
configure_file(cache_line_size.h.in include/ipc/cache_line_size.h @ONLY)

include(CheckCXXSourceCompiles)
check_cxx_source_compiles([=[
    #include <nmmintrin.h>
    __attribute__((target("sse4.2"))) unsigned crc(unsigned long long value) {
        return _mm_crc32_u64(0, value);
    }
    int main() { return __builtin_cpu_supports("sse4.2") ? crc(1) : 0; }
]=] IPC_HAVE_SSE42_CRC32C)

add_library(ipc_common STATIC
    src/futex.cpp
    src/packet_generator.cpp
    src/ring_buffer.cpp
    src/shared_memory.cpp
    src/process.cpp
    src/registration.cpp
    src/unique_fd.cpp
)
target_compile_features(ipc_common PUBLIC cxx_std_17)
if(IPC_HAVE_SSE42_CRC32C)
    target_compile_definitions(ipc_common PRIVATE IPC_HAVE_SSE42_CRC32C=1)
endif()
target_include_directories(ipc_common PUBLIC include "${CMAKE_CURRENT_BINARY_DIR}/include")
target_link_libraries(ipc_common PUBLIC Threads::Threads rt)
