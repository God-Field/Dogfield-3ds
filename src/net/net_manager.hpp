#pragma once

#include <atomic>
#include <deque>
#include <memory>
#include <string>
#include <vector>
#include <3ds.h>
#include "backend.hpp"
#include "config.hpp"

namespace gf {

enum class NetEventType {
    SignInResult,
    DeleteAccountResult,
    FunctionResult,
    DocResult,
    WatchSnapshot,
    WatchReconnected
};

struct NetEvent {
    NetEventType type;
    uint32_t tag = 0;
    int watchSlot = -1;
    std::string actionOrPath;
    bool ok = false;
    long status = 0;
    std::string error;
    nlohmann::json data;
#ifdef GODFIELD_LOG
    std::string timing;
#endif
};

class NetManager {
public:
    NetManager(AppConfig& config, AccountStore& accounts);
    ~NetManager();

    void init();
    void shutdown();

    void rebuildBackend();
    bool isSignedIn() const;
    std::string userId() const;

    // Async operations (deliver NetEvent to pollEvent())
    uint32_t signInAsync();
    uint32_t deleteAccountAsync();
    uint32_t callFunctionAsync(const std::string& action, const nlohmann::json& payload, uint32_t tag = 0);
    uint32_t readDocAsync(const std::string& path, uint32_t tag = 0);

    // Managed watch slots: 0 = room/user_count, 1 = chat_all, 2 = chat_team
    void startWatch(int slot, const std::string& path);
    void stopWatch(int slot);
    void stopAllWatches();
    /** Connects again, for example after the console slept: the old connections are dead then. */
    void restartWatches();

    bool pollEvent(NetEvent& outEvent);

private:
    bool hasTasks();
    struct ActionTask {
        enum Kind { SignIn, DeleteAccount, CallFunction, ReadDoc } kind;
        uint32_t tag = 0;
        std::string actionOrPath;
        nlohmann::json payload;
    };

    struct Watch {
        int index = 0;
        std::string path;
        std::atomic<bool> stopFlag{false}, isDone{false};
        Thread thread = nullptr;
        NetManager* owner = nullptr;
        std::shared_ptr<ServerBackend> backend;
    };

    AppConfig& config_;
    AccountStore& accounts_;
    std::shared_ptr<ServerBackend> backend_; // requests and watches that still run keep the one they started with

    LightLock queueLock_{};
    LightLock backendLock_{};
    LightEvent actionEvent_{};
    std::atomic<bool> running_{false};
    std::atomic<uint32_t> nextTag_{1};

    std::deque<ActionTask> taskQueue_;
    std::deque<NetEvent> eventQueue_;
    Thread actionThread_ = nullptr;
    std::unique_ptr<Watch> watches_[3];
    std::vector<std::unique_ptr<Watch>> stoppedWatches_; // their threads end by themselves

    void pushEvent(NetEvent ev);
    void joinStopped(bool isWaiting);
    std::shared_ptr<ServerBackend> currentBackend();
    static void actionThreadEntry(void* arg);
    static void watchThreadEntry(void* arg);
};

} // namespace gf
