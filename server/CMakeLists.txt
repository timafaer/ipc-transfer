add_executable(server
    main.cpp
    server.cpp
    reception_server.cpp
    session_manager.cpp
    client_session.cpp
    statistics.cpp
    packet_validator.cpp
)
target_link_libraries(server PRIVATE ipc_common)
