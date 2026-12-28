#pragma once

#include <atomic>
#include <mutex>
#include <string>
#include <3ds.h>

namespace gf {

/** Offers the log of a test build on port 17492: whoever connects gets the last lines and then the new ones. */
class LogServer {
public:
    ~LogServer();
    void add(const std::string& line);

private:
    void update();
    std::mutex lock_;
    std::atomic<bool> isOver_{false};
    Thread thread_ = nullptr; // the network may be busy for long
    std::string kept_; // the last lines
    size_t sent_ = 0;  // of these
    int count_ = 0;
    int listener_ = -1;
    int client_ = -1;
};

} // namespace gf
