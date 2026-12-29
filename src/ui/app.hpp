#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "audio/audio_manager.hpp"
#include "game/battle_director.hpp"
#include "game/card_summary.hpp"
#include "game/catalog.hpp"
#include "game/i18n.hpp"
#include "game/mods.hpp"
#include "game/replay.hpp"
#include "game/types.hpp"
#include "gfx/assets.hpp"
#include "gfx/painter.hpp"
#include "gfx/stereo_renderer.hpp"
#include "net/log_server.hpp"
#include "net/config.hpp"
#include "net/net_manager.hpp"
#include "ui/input.hpp"

namespace gf {

enum class Page {
    Home,
    Menu,
    Duel,
    Room,
    Settings,
    Rooms, // of a mode where everybody can join
    Replays, // the list of finished battles
    Replay
};

enum class BattleTab {
    Hand,
    Roster,
    Chat,
    Bracket // of the tournament that the battle is part of
};

/** Something that opens over the bottom screen. */
enum class Sheet {
    None,
    Trainees,
    Tiebreak,
    Language,
    Abandon,
    DeleteAccount,
    Viewer, // whose hand a replay shows
    Controls // what the buttons of the console do, with the list on the top screen
};

/** A chat message that rises over the top screen. */
struct FloatingMessage {
    std::string sender;
    std::string text;
    bool isTeam = false;
    float ageMs = 0.0f;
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

    bool init(const char* testServer, u64 startMs);
    void update(float dtMs);
    void render();
    /** After the console slept or was in the HOME Menu, when the connections are dead. */
    void reconnect() { net_.restartWatches(); }
    bool shouldQuit() const { return quit_; }

private:
    AudioManager& audio_;
    Assets& assets_;
    StereoRenderer& gfx_;
    Painter paint_;

    AppConfig config_;
    AccountStore accounts_;
    ItemCatalog catalog_;
    I18n i18n_;
    NetManager net_;
    InputState input_;

    Page page_ = Page::Home;
    bool quit_ = false;
    float timeSec_ = 0.0f;
    float frameMs_ = 0.0f;
    std::function<void()> deferred_; // runs before the next frame; the keyboard must not open while one is drawn

    // Status & overlays
    std::string statusBanner_;
    float statusTimerMs_ = 0.0f;
    bool bibleOpen_ = false;
    int bibleCatIdx_ = 0;
    int bibleSelectedIdx_ = 0;
    float bibleScroll_ = 0.0f;
    bool exchangeOpen_ = false;
    Sheet sheet_ = Sheet::None;
    int controlsPage_ = 0;
    bool areTapsBlocked_ = false; // the page under a sheet does not react

    // Everything that can be pressed can also be reached with the D-pad. Drawing collects the areas.
    struct Area { float x = 0, y = 0, w = 0, h = 0; };
    std::vector<Area> areas_;
    Area focus_;
    bool isFocusOn_ = false, isFocusUsed_ = false, hasFocus_ = false, isKeyPress_ = false, canRepeat_ = false, wereKeysLast_ = true;
    int focusScreen_ = -1;

    // What this server has: the original modes, and those of its mods that this app can show
    std::shared_ptr<const ServerMods> mods_ = std::make_shared<const ServerMods>();
    std::vector<ModeInfo> modes_ = originalModes();
    bool areModsKnown_ = false;      // or else the server has not answered yet
    bool hasAskedForMods_ = false;   // again, because this room has some that are not in the list
    RoomSetup setup_;                // of the room, and outside of rooms the one of Training, as in the original

    // The list of open rooms
    std::string listMode_;
    std::vector<OpenRoom> openRooms_;
    bool areRoomsKnown_ = false;
    uint32_t roomListTag_ = 0;
    float roomListTimerMs_ = 0.0f;
    std::string chosenRoomId_; // empty for the button above the list
    float roomScroll_ = 0.0f;
    bool isRoomListHeld_ = false;
    float roomListMoved_ = 0.0f;

    // Home / Menu / Duel state
    int menuFocus_ = 0;
    // The modes pass by in a ring. Positions count cards and go on past the last one.
    float menuScroll_ = 0.0f;
    int menuTarget_ = 0;
    bool isMenuHeld_ = false;
    bool isMenuDragged_ = false;
    float menuHeldX_ = 0.0f;
    float menuHeldScroll_ = 0.0f;
    float menuHeldMs_ = 0.0f;
    std::string panelShows_[StereoRenderer::PANELS]; // what is on each of them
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
    float rankingScroll_ = 0.0f;

    // Room & Battle state
    std::string roomMode_;
    std::string roomId_;
    std::unordered_set<uint32_t> roomTags_; // what was asked of the server for this room
    bool wasInBattle_ = false;
    float startedAt_ = 0;
    bool isStarting_ = false;  // or going back to the lobby, which a second press must not ask for again
    bool needsReload_ = false; // show the battle as the server knows it, whatever happened here
    nlohmann::json lastChats_[3];
    bool roomIsPrivate_ = false;
    bool roomJoining_ = false;
    bool roomLeaving_ = false;
    bool roomWasMember_ = false;
    float keepAliveTimerMs_ = 0.0f;
    RoomState roomState_;
    std::shared_ptr<BattleSession> battle_; // on the Replay page it is the one of the replay
    int lastGameUpdateCount_ = 0;
    int selectedHandCursor_ = 0;
    int selectedTargetCursor_ = 0;
    BattleTab battleTab_ = BattleTab::Hand;
    bool areMiraclesShown_ = false;
    std::unordered_map<int, float> giftOpenings_; // how long the gifts on the hand have been opening, by card
    /** Where a card of the hand is drawn, on its way from one place to another. */
    struct HandMotion {
        float fromX = 0, fromY = 0, fromSize = 0, toX = 0, toY = 0, toSize = 0;
        float moveMs = 0, ageMs = 0;
        bool isSeen = false;
        float lift = 0; // from 0 to 1 while the cursor is on it
    };
    std::unordered_map<int, HandMotion> handMotions_;
    int turnCursor_ = 0; // where the cursor was when the turn began
    float chatScroll_ = 0.0f;

    // Reading cards: the stylus slides over the hand, and a short tap chooses.
    int heldSlot_ = -1;
    float heldSlotMs_ = 0.0f;
    bool hasSlid_ = false;
    const ItemDefinition* previewItem_ = nullptr; // the large card on the board
    float previewMs_ = 0.0f;   // since it changed
    float previewSeen_ = 0.0f; // 0 -> 1 while it is there
    std::unordered_map<int, float> rosterForward_; // how far each prophet has come forward, 0 to 1
    std::unordered_map<int, float> fogClosed_;     // how far the fog has closed around each prophet, 0 to 1, and with 0 behind all of them
    float bibleTurn_ = 0.0f, bibleTilt_ = 0.0f;    // degrees, by the Circle Pad
    int trainingPlayers_ = 2;
    std::optional<int> trainingTiebreak_;

    // Private room chat
    std::vector<ChatMessage> chatLog_;
    std::vector<FloatingMessage> floatingMessages_;
    bool chatToTeam_ = false;
    bool chatHidden_ = false;
    int chatTeamKey_ = 0;

    /** The tournament, whose games have rooms of their own. It stays while the player goes from one to the other. */
    struct CupState {
        std::string hub;                           // the room where people signed up
        std::optional<Cup> cup;
        std::unordered_set<std::string> opened;    // rooms of own games, which open by themselves only once
        float overMs = 0;                          // since the end of the game on screen
    };
    CupState cup_;

    // The list of replays
    std::vector<ReplaySummary> replays_;
    enum class ListStatus { Loading, Ready, Failed } replaysStatus_ = ListStatus::Loading;
    bool hasMoreReplays_ = false, areReplaysMine_ = false;
    uint32_t replaysTag_ = 0;
    int chosenReplay_ = 0;
    float replayScroll_ = 0, replayListMoved_ = 0;
    bool isReplayListHeld_ = false;

    // The replay on screen
    std::unique_ptr<Replay> replay_;
    std::string loadingReplay_;   // the one on its way
    int replaySeat_ = 0;          // the number of the player that this account was in it
    std::string replayRoomId_;    // where it was opened after a battle, or empty when it is from the list
    bool isSliderHeld_ = false;

    // Helpers
    void loadLanguage(const std::string& langKey);
    void setStatus(const std::string& msg, float durationMs = 3000.0f);
    void complain(const std::exception& error);
    /** Two lines: what did not work, and why. */
    void setProblem(const std::string& what, const std::string& why);
    void processNetEvents();
    void handleNetEvent(const NetEvent& ev);
#ifdef GODFIELD_LOG
    LogServer logServer_;
    void log(const std::string& text);
    void report(float dtMs);
#endif
    void handleRoomSnapshot(const nlohmann::json& doc);
    void handleChatSnapshot(int slot, const nlohmann::json& doc);

    void enterMenu();
    void enterDuel();
    void enterRooms(const std::string& mode);
    /** To the screen from which the room was opened. */
    void exitRoom();
    void setMods(std::shared_ptr<const ServerMods> mods, bool isAnswer);
    /** Changes the cards and texts to those of a room. A battle that runs has to start over from the server's view then. */
    void enterSetup(const RoomSetup& setup);
    void applySetup();
    /** The original mode that a mode works like. */
    std::string baseOf(const std::string& mode) const;
    /** The numbers of the room that is open. */
    Rules roomRules() const;
    bool canReturn() const;
    void askRoomName();
    int chosenRoom() const;
    void chooseRoom(int index);
    void enterOpenRoom(int index);
    void openRoom(const std::string& mode, const std::string& roomId, bool isSameCup = false);
    void leaveRoom();
    /** Asks first when others count on the player. */
    void leaveLobby();
    void rememberRoom(bool isIn, const std::string& roomId);

    // Tournaments (screen_cup.cpp)
    bool isCupGame() const { return page_ == Page::Room && !cup_.hub.empty() && roomId_ != cup_.hub; }
    bool isCupContestant() const { return cup_.cup && cup_.cup->isContestant(net_.userId()); }
    void setCup(std::optional<Cup> cup);
    /** From the room where people signed up to a game or back. The chat goes on. */
    void openCupRoom(const std::string& roomId);
    void updateCup(float dtMs);
    void readyForCup();
    void updateCupHub();
    struct CupNote { std::string title, words, other; };
    /** What comes next, for the player or for everybody. */
    std::optional<CupNote> cupNote(bool isOnlyOwn) const;
    void drawCupNote(float x, float y, float w, float h, const CupNote& note);
    void drawBracket(float x, float y, float w, float h);
    void renderTopCup();
    void renderBottomCup();
    void drawCupActions(float x, float y, float w, float h);
    std::string roundName(int matches) const;

    // Replays (screen_replays.cpp)
    bool hasReplays() const;
    void enterReplays();
    void loadReplayList(bool isMore);
    void readReplayList(const NetEvent& ev);
    void chooseReplay(int index);
    void loadReplay(const std::string& id, int seat, const std::string& roomId);
    void openReplay(std::shared_ptr<const Recording> recording);
    void closeReplay();
    void updateReplays();
    void advanceReplay(float dtMs);
    void updateReplay();
    void renderTopReplays();
    void renderBottomReplays();
    void renderBottomReplay();
    void drawReplayControls();
    bool drawReplaysButton(float x, float y, float w);
    void drawClock(float x, float y, float size, uint32_t ink, uint32_t ground);
    void startTraining();
    void keepAlive(float dtMs);
    void reloadRoom();
    void watchTurn();
    std::string whyRefused() const;
    void leaveLostRoom(const std::string& reason);
    void sendRoomAction(const std::string& action, const nlohmann::json& extra = nlohmann::json::object());

    void askText(const std::string& hint, const std::string& initial, int maxLength, std::function<void(const std::string&)> done);
    void askName(std::function<void()> then = {});
    void askServerUrl();
    void setServer(const std::string& profile);
    void openBible();
    void goHome();
    void submitName();
    void enterMode(int index);
    void createRoom(const std::string& mode, nlohmann::json extra = nlohmann::json::object());
    void startDuel();
    void writeMessage();
    void selectTiebreak(std::optional<int> gf);
    void submitCommand();
    void answerOffer(bool isBuying);
    void aimAtNextEnemy(int step);
    void leaveBattle();
    void toggleCard(int slot);

    // Touch
    bool taps(float x, float y, float w, float h) const;
    /** Darkens what was drawn there while it is held, and tells when it is tapped. */
    /**
     * Moves the focus between the areas of this screen, and presses the one that has it with A.
     * It starts at the area nearest to (x, y). `keys` are the directions that move it.
     */
    void updateFocus(float x, float y, uint32_t keys = KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT, bool isRepeating = false);
    bool hasFocusAt(float x, float y) const;
    int screenId() const;
    void drawFocusRing();
    bool press(float x, float y, float w, float h, float radius);

    // Shared parts (widgets.cpp)
    void drawBackdrop(const std::string& name, bool isBottom);
    /** The room, which fades into fog and back. */
    void drawBattleBackdrop(bool isBottom);
    /** How much of the fog around this prophet is there, or with 0 behind everybody. */
    float fogAround(int fighterId) const;
    void drawTitleBar(const std::string& title, const std::string& right = "");
    /** The bars of the bottom screen, with their buttons. */
    void drawNavigation(bool hasBack);
    void drawFooter(bool hasSettings);
    bool drawBarButton(float x, float y, float w, const std::string& icon, const std::string& label = "", bool isActive = false);
    /** Of the outline around what is selected. The background of the apocalypse is pink itself. */
    uint32_t selectionColor() const;
    void drawFocus(float x, float y, float w, float h, float radius);
    bool drawMainAction(float x, float y, float w, float h, const std::string& label, bool isFocused = false, bool isEnabled = true);
    bool drawPlateButton(float x, float y, float w, float h, const std::string& label, float size, uint32_t fill, uint32_t ink, bool isFocused = false);
    bool drawTiebreakButton(float x, float y, std::optional<int> gf, bool isEnabled);
    void drawGf(float x, float y, float w, float h, float size, std::optional<int> gf);
    void drawModeCard(float x, float y, float w, float h, int index, const std::string& strip);
    bool drawServerChoice(float x, float y, float w);
    void drawNameBadge(float x, float y, float w, float h, const Fighter& fighter);
    void drawBubbleFrame(float x, float y, float w, const std::string& title, uint32_t color);
    void drawItemBubble(float x, float y, float w, const ItemDefinition& item, const ItemDisplay& display = {}, bool isDisguised = false, float turn = 0.0f);
    /** A picture, or until it is there a plate with the first letter of its name. */
    void drawArt(const std::string& key, const std::string& name, uint32_t color, float x, float y, float w, float h);
    void drawItemArt(const ItemDefinition& item, float x, float y, float size, float turn = 0.0f);
    /** A tall card with larger words. */
    void drawItemPortrait(float s, const ItemDefinition& item, bool isDisguised);
    void drawCurseBubble(float x, float y, float w, const std::string& curse);
    void drawGuardianBubble(float x, float y, float w, const std::string& guardian);
    void drawPanel(float x, float y, float w, float h, const PanelLook& look);
    void drawAlert();
    void drawSheet(Sheet sheet);
    std::string userCount(int index) const;

    // Update & Render per screen
    void updateHome();
    void updateMenu();
    void slideMenu(int step);
    void dragMenu();
    void prepareMenuRing();
    // These draw on panels and move things on, once per frame before both eyes.
    void prepareBattle();
    void prepareBible();
    void prepareCard(const ItemDefinition& item, bool isDisguised);
    void drawCardPanel(float x, float y, float scale, float turn, float tilt);
    void updateDuel();
    void updateRooms();
    void updateRoom(float dtMs);
    void updateBattle(float dtMs);
    void updateBible();
    void updateSettings();
    void updateControls();

    void renderTopHome();
    void renderBottomHome();
    void renderTopMenu();
    void renderBottomMenu();
    void renderTopDuel();
    void renderBottomDuel();
    void renderTopRooms();
    void renderBottomRooms();
    void renderTopRoomLobby();
    void renderBottomRoomLobby();
    void renderTopBible();
    void renderBottomBible();
    void renderTopSettings();
    void renderBottomSettings();
    void renderTopControls();
    void drawControlsSheet(float x, float y, float w);
    /** A button of the console, like "A", "ZL" or "START". */
    void drawKey(const std::string& key, float x, float y, float size);
    float keyWidth(const std::string& key, float size) const;
    std::string controlsLabel() const;
    std::string controlsPageName(int page) const;

    void renderTopBattle();
    void drawBoardSide(Side side);
    void drawEffect(const PlayingEffect& effect);
    void drawScenery(bool isFront);
    const HandCard* previewedCard() const;
    void drawBanners();
    void drawRoster();
    void drawFloatingMessages();
    void renderBottomBattle();
    void drawBattleBar();
    void drawHand();
    bool canPlayAgain() const;
    void playAgain();
    void moveHand();
    int slotAt(float x, float y) const;
    void drawHandCard(const HandCard& card, bool isTrade, float x, float y, float size, float labelHeight, bool isFocused, bool isDisabled);
    void drawActions();
    void drawTargets(float x, float y, float w, float h);
    void drawCardNote(float x, float y, float w, float h, const ItemDefinition& item);
    void drawExchange();
    void drawWideRoster();
    void drawChat();
    /** The words under a card of the hand. */
    struct HandLabel { std::string text; uint32_t color = 0, ground = 0; };
    HandLabel handLabel(const HandCard& card, bool isTrade) const;

    // Bible
    struct BibleTile { const ItemDefinition* item; float x, y; };
    std::vector<BibleTile> bibleTiles() const;
    /** The categories, elements, curses and guardians of the game and of the mods that are on. */
    std::vector<std::string> shownCategories() const;
    std::vector<std::string> shownElements() const;
    std::vector<std::string> shownCurses() const;
    std::vector<std::string> shownGuardians() const;
    int biblePages() const;
    std::string bibleNote(const std::string& key) const;
    std::string bibleRate(const ItemDefinition& item) const;
    void selectBiblePage(int page);
};

} // namespace gf
