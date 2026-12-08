add_executable(client
    main.cpp
    client.cpp
    reception_client.cpp
)
target_link_libraries(client PRIVATE ipc_common)
