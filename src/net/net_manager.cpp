#include "net_manager.hpp"
#include "dogfield_backend.hpp"
#include "official_backend.hpp"
#include "http_client.hpp"

namespace gf {

static constexpr size_t NET_THREAD_STACK = 96 * 1024;

NetManager::NetManager(AppConfig& config, AccountStore& accounts)
    : config_(config), accounts_(accounts)
{
    LightLock_Init(&queueLock_);
    LightLock_Init(&backendLock_);
    LightEvent_Init(&actionEvent_, RESET_ONESHOT);
    for (int i = 0; i < 3; ++i) {
        watches_[i].index = i;
        watches_[i].owner = this;
    }
}

NetManager::~NetManager() {
    shutdown();
}

void NetManager::init() {
    if (running_.load()) return;
    running_.store(true);
    rebuildBackend();
    actionThread_ = threadCreate(actionThreadEntry, this, NET_THREAD_STACK, 0x30, -1, false);
}

void NetManager::shutdown() {
    if (!running_.load()) return;
    stopAllWatches();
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
    LightLock_Lock(&backendLock_);
    if (config_.serverProfile == "official") {
        backend_ = std::make_unique<OfficialBackend>(config_, accounts_);
    } else {
        backend_ = std::make_unique<DogfieldBackend>(config_.dogfieldUrl, accounts_);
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
    if (slot < 0 || slot >= 3) return;
    stopWatch(slot);
    watches_[slot].path = path;
    watches_[slot].stopFlag.store(false);
    watches_[slot].thread = threadCreate(watchThreadEntry, &watches_[slot], NET_THREAD_STACK, 0x30, -1, false);
}

void NetManager::stopWatch(int slot) {
    if (slot < 0 || slot >= 3) return;
    watches_[slot].stopFlag.store(true);
    if (watches_[slot].thread) {
        threadJoin(watches_[slot].thread, U64_MAX);
        threadFree(watches_[slot].thread);
        watches_[slot].thread = nullptr;
    }
}

void NetManager::stopAllWatches() {
    for (int i = 0; i < 3; ++i) stopWatch(i);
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
        ev.actionOrPath = task.actionOrPath;

        LightLock_Lock(&self->backendLock_);
        ServerBackend* b = self->backend_.get();
        if (!b) {
            ev.ok = false;
            ev.error = "No backend";
        } else if (task.kind == ActionTask::SignIn) {
            ev.type = NetEventType::SignInResult;
            ev.ok = b->signIn(ev.error);
        } else if (task.kind == ActionTask::DeleteAccount) {
            ev.type = NetEventType::DeleteAccountResult;
            ev.ok = b->deleteAccount(ev.error);
        } else if (task.kind == ActionTask::CallFunction) {
            ev.type = NetEventType::FunctionResult;
            ev.ok = b->callFunction(task.actionOrPath, task.payload, ev.data, ev.status, ev.error);
        } else if (task.kind == ActionTask::ReadDoc) {
            ev.type = NetEventType::DocResult;
            ev.ok = b->readDoc(task.actionOrPath, ev.data, ev.status, ev.error);
        }
        LightLock_Unlock(&self->backendLock_);

        self->pushEvent(std::move(ev));
    }
}

void NetManager::watchThreadEntry(void* arg) {
    auto* ws = static_cast<WatchSlot*>(arg);
    NetManager* mgr = ws->owner;
    ServerBackend* b = mgr->backend_.get();
    if (!b) return;

    b->watchDoc(
        ws->path,
        &ws->stopFlag,
        [mgr, ws](const nlohmann::json& doc) {
            NetEvent ev;
            ev.type = NetEventType::WatchSnapshot;
            ev.watchSlot = ws->index;
            ev.actionOrPath = ws->path;
            ev.ok = true;
            ev.data = doc;
            mgr->pushEvent(std::move(ev));
        },
        [mgr, ws]() {
            NetEvent ev;
            ev.type = NetEventType::WatchReconnected;
            ev.watchSlot = ws->index;
            ev.actionOrPath = ws->path;
            ev.ok = true;
            mgr->pushEvent(std::move(ev));
        });
}

} // namespace gf
