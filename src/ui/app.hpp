#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "audio/audio_manager.hpp"
#include "game/battle_director.hpp"
#include "game/catalog.hpp"
#include "game/i18n.hpp"
#include "game/types.hpp"
#include "gfx/assets.hpp"
#include "gfx/stereo_renderer.hpp"
#include "net/config.hpp"
#include "net/net_manager.hpp"
#include "ui/input.hpp"

namespace gf {

enum class Page {
    Home,
    Menu,
    Duel,
    Room,
    Settings
};

enum class BattleTab {
    Hand,
    Roster,
    Chat
};

struct RankingRow {
    int rank = 0;
    std::string name;
    int score = 0;
};

class App {
public:
    App(AudioManager& audio, Assets& assets, StereoRenderer& gfx);
    ~App();

    bool init();
    void update(float dtMs);
    void render();
    bool shouldQuit() const { return quit_; }

private:
    AudioManager& audio_;
    Assets& assets_;
    StereoRenderer& gfx_;

    AppConfig config_;
    AccountStore accounts_;
    ItemCatalog catalog_;
    I18n i18n_;
    NetManager net_;
    InputState input_;

    Page page_ = Page::Home;
    bool quit_ = false;
    float timeSec_ = 0.0f;

    // Status & overlays
    std::string statusBanner_;
    float statusTimerMs_ = 0.0f;
    bool bibleOpen_ = false;
    int bibleCatIdx_ = 0;
    int bibleSelectedIdx_ = 0;
    float bibleScroll_ = 0.0f;
    bool exchangeOpen_ = false;
    bool confirmDeleteOpen_ = false;

    // Home / Menu / Duel state
    int homeFocus_ = 0;
    int menuFocus_ = 0;
    bool signedInOnce_ = false;
    bool isBusy_ = false;
    std::unordered_map<std::string, int> userCounts_;
    uint32_t createRoomTag_ = 0;
    std::string pendingCreateMode_;

    int duelRating_ = BASE_RATING;
    int duelGames_ = 0;
    bool duelHasRecord_ = false;
    std::vector<RankingRow> duelRankings_;
    uint32_t duelRecordTag_ = 0;
    uint32_t duelRankTag_ = 0;
    bool duelSearching_ = false;

    // Room & Battle state
    std::string roomMode_;
    std::string roomId_;
    bool roomIsPrivate_ = false;
    bool roomJoining_ = false;
    bool roomLeaving_ = false;
    bool roomWasMember_ = false;
    float keepAliveTimerMs_ = 0.0f;
    RoomState roomState_;
    std::unique_ptr<BattleSession> battle_;
    int lastGameUpdateCount_ = 0;
    int selectedHandCursor_ = 0;
    int selectedTargetCursor_ = 0;
    BattleTab battleTab_ = BattleTab::Hand;
    float handScroll_ = 0.0f;
    float rosterScroll_ = 0.0f;
    float chatScroll_ = 0.0f;
    int lobbyFocus_ = 0;
    int trainingPlayers_ = 2;
    int settingsFocus_ = 0;

    // Private room chat
    std::vector<ChatMessage> chatLog_;
    bool chatToTeam_ = false;
    bool chatHidden_ = false;
    int chatTeamKey_ = 0;

    // Helpers
    void loadLanguage(const std::string& langKey);
    void setStatus(const std::string& msg, float durationMs = 3000.0f);
    void processNetEvents();
    void handleRoomSnapshot(const nlohmann::json& doc);
    void handleChatSnapshot(int slot, const nlohmann::json& doc);

    void enterMenu();
    void enterDuel();
    void openRoom(const std::string& mode, const std::string& roomId);
    void leaveRoom();
    void startTraining();
    void sendRoomAction(const std::string& action, const nlohmann::json& extra = nlohmann::json::object());

    // UI widget helpers
    bool drawButton(float x, float y, float w, float h, const std::string& label, uint32_t bg, uint32_t fg, bool focused = false, float scale = 0.45f);
    void drawCardThumb(const ItemDefinition* model, float x, float y, float w, float h, bool selected = false, int order = 0, bool disabled = false, bool disguised = false, bool used = false);

    // Update & Render per screen
    void updateHome();
    void updateMenu();
    void updateDuel();
    void updateRoom(float dtMs);
    void updateBattle(float dtMs);
    void updateBible();
    void updateSettings();

    void renderTopHome(int eye);
    void renderBottomHome();
    void renderTopMenu(int eye);
    void renderBottomMenu();
    void renderTopDuel(int eye);
    void renderBottomDuel();
    void renderTopRoomLobby(int eye);
    void renderBottomRoomLobby();
    void renderTopBattle(int eye);
    void renderBottomBattle();
    void renderTopBible(int eye);
    void renderBottomBible();
    void renderBottomSettings();
};

} // namespace gf
