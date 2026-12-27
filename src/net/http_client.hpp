#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace gf {

struct HttpResponse {
    long statusCode = 0;
    std::string body;
    std::string error;
    bool ok() const { return error.empty() && statusCode >= 200 && statusCode < 300; }
};

class HttpClient {
public:
    static void initGlobal();
    static void cleanupGlobal();

    static std::string urlEncode(const std::string& value);

    static HttpResponse request(
        const std::string& method,
        const std::string& url,
        const std::vector<std::pair<std::string, std::string>>& headers,
        const std::string& body = "",
        long timeoutMs = 15000);

    // Blocking SSE stream until EOF, error, or *stopFlag becomes true.
    // Returns true if ended cleanly/stopped, false on connection/HTTP error.
    static bool streamSse(
        const std::string& url,
        const std::vector<std::pair<std::string, std::string>>& headers,
        const std::atomic<bool>* stopFlag,
        const std::function<void(const std::string& eventName, const std::string& data)>& onEvent,
        long* outStatus = nullptr);
};

} // namespace gf
