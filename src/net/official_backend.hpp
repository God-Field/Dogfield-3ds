#pragma once

#include <cstdint>
#include <string>
#include "backend.hpp"
#include "config.hpp"

namespace gf {

class OfficialBackend : public ServerBackend {
public:
    OfficialBackend(const AppConfig& config, AccountStore& accounts);

    bool isSignedIn() const override { return !uid_.empty() && !idToken_.empty(); }
    std::string userId() const override { return uid_; }

    bool signIn(std::string& outError) override;
    bool deleteAccount(std::string& outError) override;

    bool callFunction(
        const std::string& action,
        const nlohmann::json& payload,
        nlohmann::json& outResult,
        long& outStatus,
        std::string& outError) override;

    bool readDoc(
        const std::string& path,
        nlohmann::json& outDoc,
        long& outStatus,
        std::string& outError) override;

    void watchDoc(
        const std::string& path,
        const std::atomic<bool>* stopFlag,
        const std::function<void(const nlohmann::json& doc)>& onSnapshot,
        const std::function<void()>& onReconnected) override;

private:
    const AppConfig& config_;
    AccountStore& accounts_;
    std::string uid_;
    std::string idToken_;
    std::string refreshToken_;
    uint64_t expiresAtMs_ = 0;

    bool ensureToken(std::string& outError, bool forceRefresh = false);
    bool refreshAuth(std::string& outError);
    void applyAuthResponse(const nlohmann::json& body);
    std::vector<std::pair<std::string, std::string>> browserHeaders() const;
    static std::string firestoreDocUrl(const std::string& path);
};

} // namespace gf
