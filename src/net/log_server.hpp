#pragma once

#include <string>

namespace gf {

/** Offers the log of a test build on port 17492: whoever connects gets the last lines and then the new ones. */
class LogServer {
public:
    void add(const std::string& line);
    void update();

private:
    std::string kept_; // the last lines
    size_t sent_ = 0;  // of these
    int count_ = 0;
    int listener_ = -1;
    int client_ = -1;
};

} // namespace gf
