#pragma once

#include <atomic>
#include <deque>
#include <memory>
#include <string>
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

    bool pollEvent(NetEvent& outEvent);

private:
    struct ActionTask {
        enum Kind { SignIn, DeleteAccount, CallFunction, ReadDoc } kind;
        uint32_t tag = 0;
        std::string actionOrPath;
        nlohmann::json payload;
    };

    struct WatchSlot {
        int index = 0;
        std::string path;
        std::atomic<bool> stopFlag{true};
        Thread thread = nullptr;
        NetManager* owner = nullptr;
    };

    AppConfig& config_;
    AccountStore& accounts_;
    std::unique_ptr<ServerBackend> backend_;

    LightLock queueLock_{};
    LightLock backendLock_{};
    LightEvent actionEvent_{};
    std::atomic<bool> running_{false};
    std::atomic<uint32_t> nextTag_{1};

    std::deque<ActionTask> taskQueue_;
    std::deque<NetEvent> eventQueue_;
    Thread actionThread_ = nullptr;
    WatchSlot watches_[3];

    void pushEvent(NetEvent ev);
    static void actionThreadEntry(void* arg);
    static void watchThreadEntry(void* arg);
};

} // namespace gf
