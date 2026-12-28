#include "net_manager.hpp"
#include "dogfield_backend.hpp"
#include "official_backend.hpp"
#include "http_client.hpp"
#include <algorithm>

namespace gf {

static constexpr size_t NET_THREAD_STACK = 96 * 1024;
// Below the screens (0x30) and the HOME Menu (0x31). Threads of equal priority do not take turns, so a TLS handshake would freeze the picture.
static constexpr int NET_THREAD_PRIORITY = 0x38;

NetManager::NetManager(AppConfig& config, AccountStore& accounts)
    : config_(config), accounts_(accounts)
{
    LightLock_Init(&queueLock_);
    LightLock_Init(&backendLock_);
    LightEvent_Init(&actionEvent_, RESET_ONESHOT);
}

NetManager::~NetManager() {
    shutdown();
}

void NetManager::init() {
    if (running_.load()) return;
    running_.store(true);
    rebuildBackend();
    actionThread_ = threadCreate(actionThreadEntry, this, NET_THREAD_STACK, NET_THREAD_PRIORITY, -1, false);
}

void NetManager::shutdown() {
    if (!running_.load()) return;
    stopAllWatches();
    stopWatch(MOD_LIST);
    stopReplay();
    joinStopped(true);
    running_.store(false);
    LightEvent_Signal(&actionEvent_);
    if (actionThread_) {
        threadJoin(actionThread_, U64_MAX);
        threadFree(actionThread_);
        actionThread_ = nullptr;
    }
}

void NetManager::rebuildBackend() {
    stopAllWatches();
    stopWatch(MOD_LIST); // of the former server
    stopReplay();
    LightLock_Lock(&backendLock_);
    if (config_.serverProfile == "official") {
        backend_ = std::make_shared<OfficialBackend>(config_, accounts_);
    } else {
        backend_ = std::make_shared<DogfieldBackend>(config_.dogfieldUrl, accounts_);
    }
    LightLock_Unlock(&backendLock_);
}

bool NetManager::isSignedIn() const {
    return backend_ && backend_->isSignedIn();
}

std::string NetManager::userId() const {
    return backend_ ? backend_->userId() : "";
}

void NetManager::pushEvent(NetEvent ev) {
    LightLock_Lock(&queueLock_);
    eventQueue_.push_back(std::move(ev));
    LightLock_Unlock(&queueLock_);
}

bool NetManager::hasTasks() {
    LightLock_Lock(&queueLock_);
    const bool has = !taskQueue_.empty();
    LightLock_Unlock(&queueLock_);
    return has;
}

bool NetManager::pollEvent(NetEvent& outEvent) {
    LightLock_Lock(&queueLock_);
    if (eventQueue_.empty()) {
        LightLock_Unlock(&queueLock_);
        return false;
    }
    outEvent = std::move(eventQueue_.front());
    eventQueue_.pop_front();
    LightLock_Unlock(&queueLock_);
    return true;
}

uint32_t NetManager::signInAsync() {
    uint32_t t = nextTag_++;
    LightLock_Lock(&queueLock_);
    taskQueue_.push_back({ActionTask::SignIn, t, "", nullptr});
    LightLock_Unlock(&queueLock_);
    LightEvent_Signal(&actionEvent_);
    return t;
}

uint32_t NetManager::deleteAccountAsync() {
    uint32_t t = nextTag_++;
    LightLock_Lock(&queueLock_);
    taskQueue_.push_back({ActionTask::DeleteAccount, t, "", nullptr});
    LightLock_Unlock(&queueLock_);
    LightEvent_Signal(&actionEvent_);
    return t;
}

uint32_t NetManager::callFunctionAsync(const std::string& action, const nlohmann::json& payload, uint32_t tag) {
    uint32_t t = tag ? tag : nextTag_++;
    LightLock_Lock(&queueLock_);
    taskQueue_.push_back({ActionTask::CallFunction, t, action, payload});
    LightLock_Unlock(&queueLock_);
    LightEvent_Signal(&actionEvent_);
    return t;
}

uint32_t NetManager::readDocAsync(const std::string& path, uint32_t tag) {
    uint32_t t = tag ? tag : nextTag_++;
    LightLock_Lock(&queueLock_);
    taskQueue_.push_back({ActionTask::ReadDoc, t, path, nullptr});
    LightLock_Unlock(&queueLock_);
    LightEvent_Signal(&actionEvent_);
    return t;
}

void NetManager::startWatch(int slot, const std::string& path) {
    if (slot >= 0 && slot < WATCHES) startThread(slot, path, watchThreadEntry);
}

void NetManager::loadMods() {
    startThread(MOD_LIST, "mods.json", modsThreadEntry);
}

void NetManager::loadReplay(const std::string& id) {
    startThread(REPLAY, id, replayThreadEntry);
}

void NetManager::startThread(int slot, const std::string& path, ThreadFunc entry) {
    stopWatch(slot);
    if (!backend_) return;
    auto watch = std::make_unique<Watch>();
    watch->index = slot;
    watch->path = path;
    watch->owner = this;
    watch->backend = backend_;
    watch->thread = threadCreate(entry, watch.get(), NET_THREAD_STACK, NET_THREAD_PRIORITY, -1, false);
    if (!watch->thread) {
        // No memory for another stack until the old watches are gone.
        joinStopped(true);
        watch->thread = threadCreate(entry, watch.get(), NET_THREAD_STACK, NET_THREAD_PRIORITY, -1, false);
    }
    watches_[slot] = std::move(watch);
}

/** Waiting for the thread here would freeze the screens for up to a second. */
void NetManager::stopWatch(int slot) {
    if (slot < 0 || slot > REPLAY) return;
    joinStopped(false);
    if (!watches_[slot]) return;
    LightLock_Lock(&queueLock_);
    watches_[slot]->stopFlag.store(true);
    // What it already reported belongs to the place that the player leaves.
    eventQueue_.erase(std::remove_if(eventQueue_.begin(), eventQueue_.end(), [slot](const NetEvent& ev) { return ev.watchSlot == slot; }), eventQueue_.end());
    LightLock_Unlock(&queueLock_);
    if (watches_[slot]->thread) stoppedWatches_.push_back(std::move(watches_[slot]));
    watches_[slot].reset();
}

void NetManager::stopAllWatches() {
    for (int i = 0; i < WATCHES; ++i) stopWatch(i);
}

void NetManager::restartWatches() {
    HttpClient::forgetConnections();
    for (int i = 0; i < WATCHES; ++i) if (watches_[i]) startWatch(i, std::string(watches_[i]->path));
}

void NetManager::joinStopped(bool isWaiting) {
    std::erase_if(stoppedWatches_, [isWaiting](const std::unique_ptr<Watch>& watch) {
        if (!isWaiting && !watch->isDone.load()) return false;
        threadJoin(watch->thread, U64_MAX);
        threadFree(watch->thread);
        return true;
    });
}

std::shared_ptr<ServerBackend> NetManager::currentBackend() {
    LightLock_Lock(&backendLock_);
    auto backend = backend_;
    LightLock_Unlock(&backendLock_);
    return backend;
}

void NetManager::actionThreadEntry(void* arg) {
    auto* self = static_cast<NetManager*>(arg);
    while (self->running_.load()) {
        ActionTask task;
        bool hasTask = false;
        LightLock_Lock(&self->queueLock_);
        if (!self->taskQueue_.empty()) {
            task = std::move(self->taskQueue_.front());
            self->taskQueue_.pop_front();
            hasTask = true;
        }
        LightLock_Unlock(&self->queueLock_);

        if (!hasTask) {
            LightEvent_Wait(&self->actionEvent_);
            continue;
        }

        NetEvent ev;
        ev.tag = task.tag;
        [[maybe_unused]] int tries = 1;
        ev.actionOrPath = task.actionOrPath;

        const auto b = self->currentBackend();
        if (!b) {
            ev.ok = false;
            ev.error = "There is no connection to a server";
        } else if (task.kind == ActionTask::SignIn) {
            ev.type = NetEventType::SignInResult;
            ev.ok = b->signIn(ev.error);
        } else if (task.kind == ActionTask::DeleteAccount) {
            ev.type = NetEventType::DeleteAccountResult;
            ev.ok = b->deleteAccount(ev.error);
        } else if (task.kind == ActionTask::CallFunction) {
            ev.type = NetEventType::FunctionResult;
            ev.ok = b->callFunction(task.actionOrPath, task.payload, ev.data, ev.status, ev.error);
            // Without a connection the cards never left. Better to try again for a while than to let the player choose them again.
            const auto isUnsent = [&ev] { return !ev.ok && HttpClient::wasUnsent; };
            const auto& action = task.actionOrPath;
            const bool isWaitingPlayer = action == "submit-command" || action == "join-room" || action == "make-entry" || action == "cancel-entry" || action == "start-game" || action == "reset-game" || action == "create-room";
            const u64 start = osGetTime();
            while (isWaitingPlayer && isUnsent() && osGetTime() - start < 15000 && self->running_.load() && !self->hasTasks()) {
                svcSleepThread(500 * 1000 * 1000LL);
                ev.error.clear();
                ++tries;
                ev.ok = b->callFunction(task.actionOrPath, task.payload, ev.data, ev.status, ev.error);
            }
        } else if (task.kind == ActionTask::ReadDoc) {
            ev.type = NetEventType::DocResult;
            ev.ok = b->readDoc(task.actionOrPath, ev.data, ev.status, ev.error);
        }

#ifdef GODFIELD_LOG
        ev.timing = HttpClient::lastTiming + " tries=" + std::to_string(tries);
#endif
        self->pushEvent(std::move(ev));
    }
}

void NetManager::watchThreadEntry(void* arg) {
    auto* watch = static_cast<Watch*>(arg);
    // Under the lock, so that nothing arrives any more once the watch was told to stop.
    const auto report = [watch](NetEventType type, const nlohmann::json& doc) {
        NetEvent ev;
        ev.type = type;
        ev.watchSlot = watch->index;
        ev.actionOrPath = watch->path;
        ev.ok = true;
        ev.data = doc;
        NetManager* mgr = watch->owner;
        LightLock_Lock(&mgr->queueLock_);
        if (!watch->stopFlag.load()) mgr->eventQueue_.push_back(std::move(ev));
        LightLock_Unlock(&mgr->queueLock_);
    };
    watch->backend->watchDoc(
        watch->path,
        &watch->stopFlag,
        [&](const nlohmann::json& doc) { report(NetEventType::WatchSnapshot, doc); },
        [&]() { report(NetEventType::WatchReconnected, nullptr); });
    watch->isDone.store(true);
}

void NetManager::modsThreadEntry(void* arg) {
    auto* watch = static_cast<Watch*>(arg);
    while (!watch->stopFlag.load()) {
        NetEvent ev;
        ev.type = NetEventType::ModList;
        ev.watchSlot = watch->index;
        ev.actionOrPath = watch->path;
        std::string content;
        ev.ok = watch->backend->readMods(content, ev.status, ev.error);
        if (ev.ok) {
            ev.mods = std::make_shared<const ServerMods>(ServerMods::read(content));
#ifdef GODFIELD_LOG
            ev.timing = HttpClient::lastTiming;
#endif
            NetManager* mgr = watch->owner;
            LightLock_Lock(&mgr->queueLock_);
            if (!watch->stopFlag.load()) mgr->eventQueue_.push_back(std::move(ev));
            LightLock_Unlock(&mgr->queueLock_);
            break;
        }
        for (int i = 0; i < 50 && !watch->stopFlag.load(); ++i) svcSleepThread(100 * 1000 * 1000LL);
    }
    watch->isDone.store(true);
}

void NetManager::replayThreadEntry(void* arg) {
    auto* watch = static_cast<Watch*>(arg);
    NetEvent ev;
    ev.type = NetEventType::ReplayLoaded;
    ev.watchSlot = watch->index;
    ev.actionOrPath = watch->path;
    std::string content;
    if (!watch->backend->readReplay(watch->path, content, ev.error)) {
        ev.error = "loadFailed";
    } else if (!watch->stopFlag.load()) {
        try {
            ev.recording = Recording::read(std::move(content), ev.error);
        } catch (const std::exception&) {
            ev.error = "damaged";
        }
    }
    ev.ok = ev.recording != nullptr;
#ifdef GODFIELD_LOG
    ev.timing = HttpClient::lastTiming;
#endif
    NetManager* mgr = watch->owner;
    LightLock_Lock(&mgr->queueLock_);
    if (!watch->stopFlag.load()) mgr->eventQueue_.push_back(std::move(ev));
    LightLock_Unlock(&mgr->queueLock_);
    watch->isDone.store(true);
}

} // namespace gf
