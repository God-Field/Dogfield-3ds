#pragma once

#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "catalog.hpp"
#include "rules_engine.hpp"
#include "types.hpp"

namespace gf {

enum class Side { Left = 0, Right = 1 };
inline Side otherSide(Side s) { return s == Side::Left ? Side::Right : Side::Left; }

enum class CoverState { Off, Appearing, On, Fading };
enum class FogState { Clear, Closing, Closed, Opening };
enum class CardCover { None, Closed, Seen, Opening };
enum class CardGlow { None, Damage, Pulse };
enum class CommandPhase { None, Attack, Defense, Purchase };

struct Fighter {
    int id = 0;
    std::string userId;
    std::string name;
    std::string alias;
    int team = 0;
    bool isBot = false;
    StatValues stats;
    bool dead = false;
    std::vector<std::string> curses;
    std::string guardian;
    int confusionCount = 0;
    std::vector<const ItemDefinition*> usedMiracles;
    FogState fog = FogState::Clear;
    int rating = 0;
    int ratingGain = 0;
    bool hasRating = false;
    bool isJoining = false;

    const std::string& shownName() const { return alias.empty() ? name : alias; }
    bool isHidden() const { return fog != FogState::Clear; }
    bool isEnemyOf(const Fighter& other) const {
        return (team == 0 && id != other.id) || (team != other.team);
    }
    bool hasCurse(const std::string& c) const;
    std::string disease(const Rules& rules) const;
    void addCurse(const std::string& c, const Rules& rules);
    void removeCurse(const std::string& c);
    void addUsedMiracles(const std::vector<ItemSlot>& slots, const ItemCatalog& catalog);
    void removeUsedMiracles(const std::vector<ItemSlot>& slots, const ItemCatalog& catalog);
    void loadFromStatus(const PlayerStatus& ps, const ItemCatalog& catalog, const Rules& rules);
};

struct HandCard {
    int key = 0;
    int id = 0;
    const ItemDefinition* model = nullptr;
    const ItemDefinition* fake = nullptr;
    bool used = false;
    CardCover cover = CardCover::Closed;
    bool isWaking = false;
    bool isChosen = false;
    int chosenOrder = 0;

    const ItemDefinition* shown() const { return fake ? fake : model; }
    void fill(const ItemSlot& slot, const ItemCatalog& catalog);
};

struct BoardCard {
    int key = 0;
    const ItemDefinition* model = nullptr;
    bool disguised = false;
    int damage = 0;
    int hitRate = 0;
    int mpBoost = 0;
    int cpTaken = 0;
    std::string counterCurse;
    CardCover cover = CardCover::None;
    CardGlow glow = CardGlow::None;
    float animT = 0.0f; // 0 -> 1 fly-in animation
};

struct BoardBadge {
    int fighterId = 0;
    CardCover cover = CardCover::None;
};

struct BoardState {
    std::optional<BoardBadge> badges[2];
    std::vector<BoardCard> cards[2];
    std::optional<AttackPanel> attackPanel;
    std::optional<DefensePanel> defensePanel;
    std::optional<Side> panelSide[2]; // which kind on each side
    std::optional<Side> target;
    std::string guardian;
    std::optional<Side> flash;
    std::string banner; // "", "opening", "apocalypse"
    bool isOver = false;
    std::vector<int> winnerIds;
    bool isReversed = false;

    Side attackSide() const { return isReversed ? Side::Right : Side::Left; }
    Side targetSide() const { return otherSide(attackSide()); }
    Side affectedSide() const { return badges[(int)targetSide()].has_value() ? targetSide() : attackSide(); }
    void clear();
    void clearSide(Side s);
};

struct PlayingEffect {
    int key = 0;
    std::string kind; // "outcome", "word", "damage", "stat", "exchange", "purchase", "coins", "item", "removal", "curse", "disease", "disease-worse", "heaven", "curses-removed", "guardian", "confusion", "redraw", "death"
    Side side = Side::Left;
    Side fromSide = Side::Left;
    Side toSide = Side::Right;
    std::string text;
    int amount = 0;
    bool isDark = false;
    bool isBought = false;
    bool isOffering = false;
    bool isOpen = false;
    int step = 1;
    int team = 0;
    StatValues before;
    StatValues after;
    std::string curse;
    std::string curse2;
    std::vector<std::string> curses;
    std::string guardian;
    std::string move; // "arrives", "attacks", "leaves"
    const ItemDefinition* model = nullptr;
    std::vector<const ItemDefinition*> models;
    float elapsedMs = 0.0f;
    float durationMs = 500.0f;
};

struct CommandState {
    CommandPhase phase = CommandPhase::None;
    std::optional<AttackPanel> incoming;
    std::vector<int> chosenIndices; // indices in hand
    int aimPlayerId = 0;
    std::optional<StatValues> exchange;
    std::string alertKey;
};

class BattleSession {
public:
    BattleSession(const ItemCatalog& catalog, const Rules& rules, std::string selfUserId, bool isDuel, bool hasTurnLimit = true);

    void receive(const GameState& gs);
    void update(float dtMs);

    // Command interaction
    bool canChooseHandCard(int handIndex) const;
    void toggleHandCard(int handIndex);
    void aimAt(int fighterId);
    void changeExchange(bool isMp, int delta);
    std::optional<nlohmann::json> buildSubmitCommand(std::string& outAlert);
    nlohmann::json buildPurchaseCommand(bool bought);

    // Queries
    const std::vector<Fighter>& fighters() const { return fighters_; }
    const Fighter* self() const;
    Fighter* findFighter(int id);
    const Fighter* findFighter(int id) const;
    std::vector<const Fighter*> aliveFighters() const;
    std::vector<const Fighter*> enemiesOfSelf() const;

    const std::vector<HandCard>& hand() const { return hand_; }
    const std::optional<HandCard>& tradeCard() const { return tradeCard_; }
    const BoardState& board() const { return board_; }
    const std::vector<PlayingEffect>& effects() const { return effects_; }
    const CommandState& command() const { return command_; }

    bool hasStarted() const { return hasStarted_; }
    bool isPlaying() const { return isPlaying_; }
    bool isOver() const { return isOver_; }
    bool canAbandon() const;
    int doomCount() const { return doomCount_; }
    std::optional<int> doomLimit() const { return doomLimit_; }
    bool isLastJudgment() const { return doomLimit_.has_value() && doomCount_ >= *doomLimit_; }
    CoverState fogCover() const { return fogCover_; }
    CoverState darknessCover() const { return darknessCover_; }
    bool isDark() const { return isLastJudgment() && fogCover_ != CoverState::On; }

    float turnRemainingMs() const { return turnRemainingMs_; }
    /** Nothing where a turn may last forever, as in Training. */
    float turnTotalMs() const { return turnTotalMs_; }
    /** The last third of a turn. */
    bool isTurnAlarming() const { return turnTotalMs_ > 0.0f && turnRemainingMs_ < turnTotalMs_ / 3.0f; }
    bool isOwnTurn() const { return command_.phase != CommandPhase::None && !isPlaying_; }
    bool canKickTimeout() const { return turnKickReady_; }

    std::optional<std::string> popSound();

private:
    void clearOwnPreview(Side side);
    struct Step {
        float waitMs = 0.0f;
        std::function<void()> action;
    };

    const ItemCatalog& catalog_;
    Rules rules_;
    std::string selfUserId_;
    bool isDuel_ = false;
    int nextKey_ = 1;

    std::vector<Fighter> fighters_;
    std::vector<HandCard> hand_;
    std::optional<HandCard> tradeCard_;
    BoardState board_;
    std::vector<PlayingEffect> effects_;
    CommandState command_;

    bool hasStarted_ = false;
    bool isPlaying_ = false;
    bool isOver_ = false;
    int doomCount_ = 0;
    std::optional<int> doomLimit_;
    int updateCount_ = 0;
    CoverState fogCover_ = CoverState::Off;
    CoverState darknessCover_ = CoverState::Off;

    float turnRemainingMs_ = 0.0f;
    float turnTotalMs_ = 60000.0f;
    bool turnTimerActive_ = false;
    bool turnKickReady_ = false;

    std::deque<GameState> pendingSnapshots_;
    std::deque<Step> steps_;
    float stepTimerMs_ = 0.0f;
    std::deque<std::string> soundQueue_;

    void pushSound(const std::string& s) { soundQueue_.push_back(s); }
    float paced(float ms) const { return ms * static_cast<float>(rules_.animationPercent) / 100.0f; }

    void loadImmediate(const GameState& gs);
    void enqueueSnapshot(const GameState& gs);
    void enqueueEvent(const BattleEvent& ev);
    void startTurn();
    void startCommand(CommandPhase phase);
    void stopCommand();
    void updateCommandPanels();
    void arrangeHand(bool keepOrder = false);
    void settleHand(int commandCardId = 0);
    int addEffect(PlayingEffect eff);
    /** An effect of this kind on one side of the board. */
    PlayingEffect makeEffect(const std::string& kind, Side side, float ms) const;
    void showCoins(Side from, Side to, int amount, float ms);
    void removeEffect(int key);
};

} // namespace gf
