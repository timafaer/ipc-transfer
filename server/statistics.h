#pragma once

#include <condition_variable>
#include <mutex>
#include <thread>

namespace ipc {

class SessionManager;

class Statistics {
public:
    Statistics(SessionManager& sessions, bool verbose);

    void start      ();
    void requestStop();
    void join       ();

private:
    void reportLoop();

private:
    SessionManager& _sessions;
    bool            _verbose;

    std::thread             _worker;
    std::mutex              _mutex;
    std::condition_variable _cv;
    bool                    _stopping = false;
};

}
