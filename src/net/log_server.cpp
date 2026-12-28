#ifdef GODFIELD_LOG
#include "log_server.hpp"
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace gf {

static constexpr size_t KEPT = 48 * 1024;

static void stopWaiting(int socket) { fcntl(socket, F_SETFL, fcntl(socket, F_GETFL, 0) | O_NONBLOCK); }

LogServer::~LogServer() {
    isOver_ = true;
    if (thread_) {
        threadJoin(thread_, U64_MAX);
        threadFree(thread_);
    }
    if (client_ >= 0) close(client_);
    if (listener_ >= 0) close(listener_);
}

void LogServer::add(const std::string& line) {
    if (!thread_) {
        thread_ = threadCreate([](void* self) {
            auto* server = static_cast<LogServer*>(self);
            while (!server->isOver_) {
                server->update();
                svcSleepThread(250 * 1000 * 1000);
            }
        }, this, 16 * 1024, 0x39, -1, false);
    }
    std::lock_guard<std::mutex> guard(lock_);
    kept_ += std::to_string(++count_) + " " + line + "\n";
    if (kept_.size() <= KEPT) return;
    const size_t cut = kept_.find('\n', kept_.size() - KEPT / 2) + 1;
    kept_.erase(0, cut);
    sent_ -= std::min(sent_, cut);
}

void LogServer::update() {
    if (listener_ < 0) {
        listener_ = socket(AF_INET, SOCK_STREAM, 0);
        if (listener_ < 0) return;
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(17492);
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        stopWaiting(listener_);
        if (bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 || listen(listener_, 1) != 0) {
            close(listener_);
            listener_ = -1;
            return;
        }
    }
    const int next = accept(listener_, nullptr, nullptr);
    if (next >= 0) {
        if (client_ >= 0) close(client_);
        client_ = next;
        stopWaiting(client_);
        std::lock_guard<std::mutex> guard(lock_);
        sent_ = 0;
    } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
        close(listener_); // opened again next time
        listener_ = -1;
    }
    if (client_ < 0) return;
    std::string part;
    {
        std::lock_guard<std::mutex> guard(lock_);
        part = kept_.substr(sent_, 4096);
    }
    if (part.empty()) return;
    const ssize_t count = send(client_, part.data(), part.size(), 0);
    std::lock_guard<std::mutex> guard(lock_);
    if (count > 0) sent_ += static_cast<size_t>(count);
    else if (count < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
        close(client_);
        client_ = -1;
    }
}

} // namespace gf
#endif
