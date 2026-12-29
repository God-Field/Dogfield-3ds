#include "app.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include "theme.hpp"

namespace gf {

using namespace theme;

namespace {

/** The original has no words for these. tools/build_assets.py puts the letters of this file in the fonts. */
struct ControlTexts {
    std::string controls, byTouch;
    std::string battle, menus, replays;
    // In battle
    std::string moveInHand, chooseCard, submit, backToHand, aim, handOrPlayers, leaveBattle;
    // In menus
    std::string moveFrame, press, back, start, modes, depth, exit;
    // In the Bible
    std::string chooseEntry, turnCard, turnPage, close;
    // In a replay
    std::string play, jump, speed, whoseHand, handOrRoster;
};

const std::map<std::string, ControlTexts> TEXTS = {
    {"en", {"Controls", "Everything can also be done by touch.",
        "Battle", "Menus", "Replays",
        "Move through your hand", "Choose a card or put it back", "Submit your move / buy / play again", "Back to your hand / do not buy", "Aim at another enemy", "Your hand / players and chat", "Leave the battle",
        "Move the orange frame", "Press what is in the frame", "Back", "Start the battle", "Previous or next mode", "3D on or off", "Exit the game (first screen)",
        "Choose an entry", "Turn the picture in 3D", "Previous or next page", "Close",
        "Play or pause", "Previous or next turn", "Change the speed", "Choose whose hand is shown", "The hand / the players"}},
    {"ja", {"操作方法", "すべてタッチでも操作できます。",
        "バトル", "メニュー", "リプレイ",
        "手札の中を移動", "カードを選ぶ・戻す", "決定・買う・<br>もう一度遊ぶ", "手札に戻る・<br>買わない", "ほかの敵をねらう", "手札 /<br>預言者とチャット", "戦いをやめる",
        "オレンジの枠を<br>動かす", "枠の中の<br>ボタンを押す", "戻る", "戦いを始める", "前・次のモード", "3Dのオン・オフ", "ゲームを終了<br>（最初の画面）",
        "項目を選ぶ", "絵を3Dで回す", "前・次のページ", "閉じる",
        "再生・一時停止", "前・次のターン", "速さを変える", "だれの手札を<br>見るか選ぶ", "手札 / 預言者"}},
    {"es", {"Controles", "Todo se puede hacer también tocando la pantalla.",
        "Batalla", "Menús", "Repeticiones",
        "Moverse por la mano", "Elegir o devolver una carta", "Confirmar / comprar / jugar otra vez", "Volver a la mano / no comprar", "Apuntar a otro enemigo", "Tu mano / jugadores y chat", "Salir de la batalla",
        "Mover el marco naranja", "Pulsar lo que está en el marco", "Volver", "Comenzar la batalla", "Modo anterior o siguiente", "Activar o quitar el 3D", "Salir del juego (primera pantalla)",
        "Elegir una entrada", "Girar la imagen en 3D", "Página anterior o siguiente", "Cerrar",
        "Reproducir o pausar", "Turno anterior o siguiente", "Cambiar la velocidad", "Elegir de quién es la mano visible", "La mano / los jugadores"}},
    {"fr", {"Commandes", "Tout peut aussi se faire au toucher.",
        "Bataille", "Menus", "Rediffusions",
        "Parcourir la main", "Choisir ou reposer une carte", "Valider / acheter / rejouer", "Retour à la main / ne pas acheter", "Viser un autre ennemi", "Votre main / joueurs et chat", "Quitter la bataille",
        "Déplacer le cadre orange", "Appuyer sur ce qui est encadré", "Retour", "Débuter la partie", "Mode précédent ou suivant", "Activer ou couper la 3D", "Quitter le jeu (premier écran)",
        "Choisir une entrée", "Tourner l'image en 3D", "Page précédente ou suivante", "Fermer",
        "Lecture ou pause", "Tour précédent ou suivant", "Changer la vitesse", "Choisir la main à montrer", "La main / les joueurs"}},
    {"ko", {"조작 방법", "모든 조작은 터치로도 할 수 있습니다.",
        "배틀", "메뉴", "리플레이",
        "손패에서 이동", "카드 선택 / 되돌리기", "결정 / 구매 / 다시 하기", "손패로 돌아가기 /<br>구매하지 않기", "다른 적 조준", "손패 / 예언자와 채팅", "배틀 나가기",
        "주황색 테두리 이동", "테두리 안의<br>버튼 누르기", "뒤로", "배틀 시작하기", "이전 / 다음 모드", "3D 켜기 / 끄기", "게임 종료 (첫 화면)",
        "항목 선택", "그림을 3D로 돌리기", "이전 / 다음 페이지", "닫기",
        "재생 / 일시 정지", "이전 / 다음 턴", "속도 변경", "누구의 손패를<br>볼지 선택", "손패 / 예언자"}},
    {"pt", {"Controles", "Tudo também pode ser feito pelo toque.",
        "Batalha", "Menus", "Replays",
        "Mover pela mão", "Escolher ou devolver uma carta", "Confirmar / comprar / jogar de novo", "Voltar à mão / não comprar", "Mirar em outro inimigo", "Sua mão / jogadores e chat", "Sair da batalha",
        "Mover a moldura laranja", "Apertar o que está na moldura", "Voltar", "Iniciar a batalha", "Modo anterior ou seguinte", "Ligar ou desligar o 3D", "Sair do jogo (primeira tela)",
        "Escolher um item", "Girar a imagem em 3D", "Página anterior ou seguinte", "Fechar",
        "Reproduzir ou pausar", "Turno anterior ou seguinte", "Mudar a velocidade", "Escolher de quem é a mão mostrada", "A mão / os jogadores"}},
    {"ru", {"Управление", "Всё можно делать и касанием.",
        "Битва", "Меню", "Повторы",
        "Перемещение по руке", "Выбрать карту или вернуть её", "Подтвердить / купить / сыграть ещё", "Назад к руке / не покупать", "Выбрать другого врага", "Ваша рука / игроки и чат", "Выйти из битвы",
        "Двигать оранжевую рамку", "Нажать то, что в рамке", "Назад", "Начать битву", "Предыдущий или следующий режим", "Включить или выключить 3D", "Выйти из игры (первый экран)",
        "Выбрать запись", "Повернуть картинку в 3D", "Предыдущая или следующая страница", "Закрыть",
        "Пуск или пауза", "Предыдущий или следующий ход", "Изменить скорость", "Выбрать, чью руку показать", "Рука / игроки"}},
    {"tr", {"Kontroller", "Her şey dokunarak da yapılabilir.",
        "Savaş", "Menüler", "Tekrarlar",
        "Eldeki kartlarda gezin", "Kart seç veya geri koy", "Onayla / satın al / yeniden oyna", "Ele dön / satın alma", "Başka bir düşmanı hedefle", "Elin / oyuncular ve sohbet", "Savaştan ayrıl",
        "Turuncu çerçeveyi oynat", "Çerçevedekine bas", "Geri", "Savaşı başlat", "Önceki veya sonraki mod", "3D'yi aç veya kapat", "Oyundan çık (ilk ekran)",
        "Bir öğe seç", "Resmi 3D çevir", "Önceki veya sonraki sayfa", "Kapat",
        "Oynat veya duraklat", "Önceki veya sonraki tur", "Hızı değiştir", "Kimin elinin görüneceğini seç", "El / oyuncular"}},
    {"zh-hans", {"操作说明", "所有操作也可以用触摸完成。",
        "战斗", "菜单", "回放",
        "在手牌中移动", "选择或放回卡牌", "确定 / 购买 /<br>再玩一次", "返回手牌 / 不买", "瞄准其他敌人", "手牌 / 预言者和聊天", "离开战斗",
        "移动橙色框", "按下框中的按钮", "返回", "开始游戏", "上一个或下一个模式", "打开或关闭3D", "退出游戏<br>（首个画面）",
        "选择条目", "以3D转动图片", "上一页或下一页", "关闭",
        "播放或暂停", "上一回合或下一回合", "改变速度", "选择显示谁的手牌", "手牌 / 预言者"}},
    {"zh-hant", {"操作說明", "所有操作也可以用觸控完成。",
        "戰鬥", "選單", "重播",
        "在手牌中移動", "選擇或放回卡牌", "確定 / 購買 /<br>再玩一次", "返回手牌 / 不買", "瞄準其他敵人", "手牌 / 預言者和聊天", "離開戰鬥",
        "移動橙色框", "按下框中的按鈕", "返回", "開始遊戲", "上一個或下一個模式", "開啟或關閉3D", "退出遊戲<br>（首個畫面）",
        "選擇條目", "以3D轉動圖片", "上一頁或下一頁", "關閉",
        "播放或暫停", "上一回合或下一回合", "改變速度", "選擇顯示誰的手牌", "手牌 / 預言者"}},
};

const ControlTexts& textsIn(const std::string& language) {
    const auto texts = TEXTS.find(language);
    return texts == TEXTS.end() ? TEXTS.at("en") : texts->second;
}

/** How the line of a control enters the picture, if what it does is to be seen there. */
enum class Link { None, FromSide, FromEdge };

/** Some buttons of the console, with a space between them, and what they do. Four on either side of the picture. */
struct Control {
    const char* keys;
    std::string label;
    bool isRight;
    int row;
    Link link = Link::None;
    float x = 0, y = 0; // where the line ends on the top screen
};

constexpr float KEY = 16, ROWS_TOP = 24, ROW_STEP = 54, COLUMN = 104, LEFT_EDGE = 110, RIGHT_EDGE = 290;

/** A small picture of a screen, drawn with the measures of the real one. */
struct Miniature {
    const Painter& paint;
    float left, top, scale;

    float x(float at) const { return left + at * scale; }
    float y(float at) const { return top + at * scale; }
    void frame(float w, float h) const { paint.round(left - 4, top - 4, w * scale + 8, h * scale + 8, 5, TEXT); }
    void rect(float ax, float ay, float w, float h, uint32_t color) const { paint.rect(x(ax), y(ay), w * scale, h * scale, color); }
    void round(float ax, float ay, float w, float h, uint32_t color, float radius = 4) const { paint.round(x(ax), y(ay), w * scale, h * scale, radius, color); }
    void framed(float ax, float ay, float w, float h, uint32_t fill, uint32_t border) const { paint.framed(x(ax), y(ay), w * scale, h * scale, 4, fill, border, 1); }
    void sprite(const std::string& key, float ax, float ay, float w, float h) const { paint.sprite(key, x(ax), y(ay), w * scale, h * scale); }
    void icon(const std::string& key, float ax, float ay, float size, uint32_t color) const { paint.icon("icons/" + key, x(ax), y(ay), size * scale, color); }
    void text(const std::string& text, float ax, float ay, float w, float h, float size, uint32_t color) const { paint.text(text, x(ax), y(ay), w * scale, h * scale, {size, color, true, Align::Center}); }

    void bar(bool hasPlayers) const {
        rect(0, 0, 320, 22, BRAND);
        round(4, 2, 44, 18, MINT, 2);
        icon("back", 17, 2, 18, BRAND);
        round(236, 2, 80, 18, MINT, 2);
        icon("reference", 267, 2, 18, BRAND);
        if (!hasPlayers) return;
        round(60, 2, 44, 18, MINT, 2);
        icon("users", 73, 2, 18, BRAND);
    }
    void hand(int chosen) const {
        static const char* const cards[] = {"weapons/angel-knife", "weapons/bouncing-sword", "armor/angel-shield", "weapons/death-s-scythe", "weapons/fire-crossbow",
                                            "armor/burning-jacket", "weapons/flash-dagger", "armor/crystal-board", "armor/angel-cap", "armor/amber-breastplate"};
        for (int i = 0; i < 10; ++i) {
            const float ax = 3.5f + (i % 5) * 63, ay = 27 + (i / 5) * 80;
            if (i == chosen) rect(ax - 4, ay - 2, 69, 79, HOT_PINK);
            sprite(std::string("items/") + cards[i], ax, ay, 61, 61);
            rect(ax, ay + 61, 61, 14, MINT_PALE);
        }
    }
};

constexpr int PAGES = 4;

} // namespace

std::string App::controlsLabel() const { return textsIn(config_.language).controls; }

float App::keyWidth(const std::string& key, float size) const {
    if (key.rfind("pad", 0) == 0) return std::round(size / 3) * 3;
    if (key.size() == 1 && key != "L" && key != "R") return size;
    if (key == "circle") return size;
    const float letterSize = size * (key.size() > 2 ? 0.52f : 0.64f);
    return std::max(size * 1.3f, std::round(paint_.width(key, letterSize, true) + size * 0.6f));
}

static uint32_t keyColor(const std::string& key) {
    // The colours that the letters have on the console
    static const std::map<std::string, uint32_t> letters = {{"A", rgb(0xd93a3a)}, {"B", rgb(0xd99a00)}, {"X", rgb(0x2f73d0)}, {"Y", rgb(0x2f9e4c)}};
    const auto letter = letters.find(key);
    return letter == letters.end() ? TEXT : letter->second;
}

/** Pads name the arms that are lit: "pad", "pad-x" and "pad-y". */
void App::drawKey(const std::string& key, float x, float y, float size) {
    if (key.rfind("pad", 0) == 0) {
        const float arm = std::round(size / 3), length = arm * 3;
        const bool isAcross = key != "pad-y", isUpright = key != "pad-x";
        const uint32_t dim = rgb(0xb4bab8);
        // The arms that are meant lie on top.
        paint_.round(x, y + arm, length, arm, 2, isAcross ? TEXT : dim);
        paint_.round(x + arm, y, arm, length, 2, isUpright ? TEXT : dim);
        if (!isUpright) paint_.round(x, y + arm, length, arm, 2, TEXT);
        return;
    }
    const float width = keyWidth(key, size);
    if (key == "circle") {
        paint_.round(x, y, size, size, size / 2, rgb(0xb4bab8));
        paint_.round(x + 3, y + 3, size - 6, size - 6, size / 2 - 3, TEXT);
    } else if (width == size) {
        paint_.round(x, y, size, size, size / 2, keyColor(key));
        paint_.text(key, x, y, size, size, {size * 0.72f, rgb(0xffffff), true, Align::Center});
    } else {
        paint_.round(x, y, width, size, key.size() > 2 ? size / 2 : 5, TEXT);
        paint_.text(key, x, y, width, size, {size * (key.size() > 2 ? 0.52f : 0.64f), rgb(0xffffff), true, Align::Center});
    }
}

std::string App::controlsPageName(int page) const {
    const ControlTexts& texts = textsIn(config_.language);
    return page == 0 ? texts.battle : page == 1 ? texts.menus : page == 2 ? i18n_.reference("reference") : texts.replays;
}

void App::renderTopControls() {
    const ControlTexts& t = textsIn(config_.language);
    const std::string bible = i18n_.reference("reference");
    paint_.rect(-8, 0, 416, 240, CREAM);
    drawTitleBar(t.controls, controlsPageName(controlsPage_));
    paint_.setDepth(0.2f);

    const Miniature mini{paint_, 120, 70, 0.5f};
    std::vector<Control> controls;
    auto to = [&](const char* keys, const std::string& label, bool isRight, int row, Link link, float x, float y) {
        controls.push_back({keys, label, isRight, row, link, mini.x(x), mini.y(y)});
    };
    if (controlsPage_ != 2) mini.frame(320, 240);
    if (controlsPage_ == 0) {
        mini.sprite("screens/room", 0, 0, 320, 240);
        mini.hand(4);
        mini.rect(0, 187, 320, 4, BRAND);
        mini.rect(4, 193, 42, 42, rgb(0xb4bab8));
        mini.framed(52, 193, 140, 20, NEUTRAL, SLATE);
        mini.text(config_.playerName, 58, 193, 128, 20, 8, BRAND);
        mini.framed(52, 215, 140, 20, NEUTRAL, HOT_PINK);
        mini.text("Ebvoxo", 58, 215, 128, 20, 8, INDIGO);
        mini.framed(196, 193, 120, 42, MINT_PALE, SLATE);
        mini.text("ATK5", 200, 193, 112, 42, 16, SLATE);
        mini.bar(true);
        to("ZL ZR", t.handOrPlayers, false, 0, Link::FromEdge, 66, 10);
        to("START", t.leaveBattle, false, 1, Link::FromSide, 10, 11);
        to("pad", t.moveInHand, false, 2, Link::FromSide, 24, 142);
        to("L R", t.aim, false, 3, Link::FromEdge, 72, 228);
        to("Y", bible, true, 0, Link::FromEdge, 304, 10);
        to("A", t.chooseCard, true, 1, Link::FromSide, 296, 42);
        to("B", t.backToHand, true, 2, Link::FromSide, 296, 142);
        to("X", t.submit, true, 3, Link::FromEdge, 307, 229);
    } else if (controlsPage_ == 1) {
        mini.sprite("screens/menu", 0, 0, 320, 240);
        for (float left : {0.0f, 278.0f}) mini.rect(left, 36, 42, 108, left > 0 ? BRAND : CREAM_YELLOW);
        mini.framed(57, 33, 206, 113, LAVENDER, BRAND_BLUE);
        mini.text(i18n_.modeName("training"), 64, 36, 192, 60, 17, BRAND_BLUE);
        mini.rect(59, 98, 202, 24, BRAND_BLUE);
        for (int i = 0; i < 5; ++i) mini.round(120 + i * 17, 154, 9, 9, i == 0 ? HOT_PINK : BRAND, 2);
        mini.rect(55, 173, 210, 42, ORANGE);
        mini.framed(60, 178, 200, 32, CREAM_YELLOW, TAN);
        mini.icon("back", 70, 184, 20, TEXT);
        mini.text(i18n_.modeName("training"), 92, 178, 150, 32, 11, TEXT);
        mini.rect(0, 218, 320, 22, BRAND);
        mini.round(112, 220, 96, 18, MINT, 2);
        mini.icon("settings", 151, 220, 18, BRAND);
        mini.bar(false);
        to("B", t.back, false, 0, Link::FromEdge, 12, 10);
        to("L R", t.modes, false, 1, Link::FromSide, 20, 90);
        to("pad", t.moveFrame, false, 2, Link::FromSide, 57, 194);
        to("START", t.exit, false, 3, Link::None, 0, 0);
        to("Y", bible, true, 0, Link::FromEdge, 304, 10);
        to("X", t.start, true, 1, Link::None, 0, 0);
        to("A", t.press, true, 2, Link::FromSide, 248, 194);
        to("SELECT", t.depth, true, 3, Link::None, 0, 0);
    } else if (controlsPage_ == 2) {
        // Both screens: the picture that turns is on the upper one.
        const Miniature upper{paint_, 124, 30, 0.38f}, lower{paint_, 139, 137, 0.38f};
        upper.frame(400, 240);
        upper.rect(0, 0, 400, 240, CHAT_GREEN);
        upper.rect(0, 0, 400, 20, BRAND);
        upper.framed(130, 34, 140, 196, MINT_PALE, BRAND);
        upper.rect(138, 42, 124, 22, YELLOW_PALE);
        upper.sprite("items/weapons/fire-crossbow", 140, 72, 120, 120);
        lower.frame(320, 240);
        lower.rect(0, 0, 320, 240, CHAT_GREEN);
        for (int i = 0; i < 9; ++i) lower.rect(8, 27 + i * 23, 82, 20, i == 3 ? BLUE_LIGHT : BLUE);
        static const char* const tiles[] = {"angel-knife", "bouncing-sword", "death-s-scythe", "flash-dagger", "fire-crossbow"};
        lower.rect(94 + 4 * 44 - 5, 22, 52, 52, HOT_PINK);
        for (int i = 0; i < 20; ++i) lower.sprite(std::string("items/weapons/") + tiles[(i + i / 5 * 3) % 5], 94 + (i % 5) * 44, 27 + (i / 5) * 44, 42, 42);
        lower.rect(0, 0, 320, 22, BRAND);
        lower.round(4, 2, 44, 18, MINT, 2);
        lower.icon("back", 17, 2, 18, BRAND);
        controls = {{"B Y", t.close, false, 2, Link::FromSide, lower.x(12), lower.y(11)}, {"L R", t.turnPage, false, 3, Link::FromSide, lower.x(24), lower.y(106)},
                    {"circle", t.turnCard, true, 1, Link::FromSide, upper.x(250), upper.y(150)}, {"pad", t.chooseEntry, true, 2, Link::FromSide, lower.x(300), lower.y(44)}};
    } else {
        mini.sprite("screens/room", 0, 0, 320, 240);
        mini.hand(-1);
        mini.rect(0, 190, 320, 50, BRAND);
        mini.rect(12, 198, 236, 5, rgb(0xeeffee, 90));
        mini.rect(12, 198, 90, 5, YELLOW_PALE);
        mini.round(94, 192, 16, 16, YELLOW_PALE);
        for (const auto& [left, width] : {std::pair{6, 44}, {54, 58}, {116, 44}, {164, 38}, {206, 108}}) mini.round(left, 210, width, 27, MINT);
        const float middle = mini.y(223.5f);
        paint_.rect(mini.x(20), middle - 4, 2, 8, BRAND);
        paint_.triangle(mini.x(36), middle - 4, mini.x(24), middle, mini.x(36), middle + 4, BRAND);
        paint_.triangle(mini.x(76), middle - 5, mini.x(76), middle + 5, mini.x(94), middle, BRAND);
        paint_.triangle(mini.x(130), middle - 4, mini.x(130), middle + 4, mini.x(142), middle, BRAND);
        paint_.rect(mini.x(143), middle - 4, 2, 8, BRAND);
        mini.text("2x", 164, 210, 38, 27, 10, BRAND);
        mini.text(config_.playerName, 212, 210, 70, 27, 8, BRAND);
        mini.bar(true);
        to("ZL ZR", t.handOrRoster, false, 0, Link::FromEdge, 66, 10);
        to("B", t.back, false, 1, Link::FromSide, 10, 11);
        to("pad-x", t.jump, false, 2, Link::FromSide, 10, 224);
        to("A X", t.play, false, 3, Link::FromEdge, 66, 230);
        to("Y", bible, true, 0, Link::FromEdge, 304, 10);
        to("L R", t.whoseHand, true, 2, Link::FromSide, 304, 224);
        to("pad-y", t.speed, true, 3, Link::FromEdge, 183, 238);
    }

    // The lines, first their light edges, so that they do not cut each other
    for (const bool isEdge : {true, false}) {
        for (const Control& control : controls) {
            if (control.link == Link::None) continue;
            const float grow = isEdge ? 1 : 0, from = control.isRight ? RIGHT_EDGE : LEFT_EDGE + 2, height = ROWS_TOP + control.row * ROW_STEP + KEY / 2;
            const uint32_t color = isEdge ? rgb(0xffffff) : keyColor(std::string(control.keys, 1).find_first_of("ABXY") == 0 ? std::string(control.keys, 1) : "");
            auto across = [&](float a, float b, float y) { paint_.rect(std::min(a, b) - grow, y - 1 - grow, std::fabs(a - b) + 2 * grow, 2 + 2 * grow, color); };
            auto upright = [&](float a, float b, float x) { paint_.rect(x - 1 - grow, std::min(a, b) - 1 - grow, 2 + 2 * grow, std::fabs(a - b) + 2 + 2 * grow, color); };
            if (control.link == Link::FromEdge) {
                across(from, control.x, height);
                upright(height, control.y, control.x);
            } else {
                const float turn = control.isRight ? RIGHT_EDGE - 3 : LEFT_EDGE + 4;
                across(from, turn, height);
                upright(height, control.y, turn);
                across(turn, control.x, control.y);
            }
            paint_.round(control.x - 3 - grow, control.y - 3 - grow, 6 + 2 * grow, 6 + 2 * grow, 3 + grow, color);
        }
    }

    for (const Control& control : controls) {
        std::vector<std::string> keys;
        for (const char* at = control.keys; *at; ++at) {
            if (at == control.keys || *at == ' ') keys.emplace_back();
            if (*at != ' ') keys.back() += *at;
        }
        float width = -4;
        for (const std::string& key : keys) width += keyWidth(key, KEY) + 4;
        const float y = ROWS_TOP + control.row * ROW_STEP;
        float x = control.isRight ? RIGHT_EDGE : LEFT_EDGE - width;
        for (const std::string& key : keys) {
            drawKey(key, x, y, KEY);
            x += keyWidth(key, KEY) + 4;
        }
        paint_.paragraph(control.label, control.isRight ? RIGHT_EDGE : LEFT_EDGE - COLUMN - 1, y + KEY + 1, COLUMN, 35, {11, TEXT, true, control.isRight ? Align::Left : Align::Right}, 1.1f);
    }
}

void App::drawControlsSheet(float x, float y, float w) {
    paint_.text(controlsLabel(), x + 40, y + 6, w - 80, 24, {20, BRAND, true, Align::Center});
    paint_.icon("icons/close", x + w - 32, y + 8, 20, BRAND);
    if (press(x + w - 36, y + 4, 28, 28, 7)) {
        audio_.play("click");
        sheet_ = Sheet::None;
    }
    for (int page = 0; page < PAGES; ++page) {
        const float left = x + 10 + (page % 2) * ((w - 14) / 2), top = y + 40 + (page / 2) * 46;
        if (drawPlateButton(left, top, (w - 26) / 2, 40, controlsPageName(page), 17, page == controlsPage_ ? ORANGE_DARK : BRAND, MINT)) {
            audio_.play("click");
            controlsPage_ = page;
        }
    }
    paint_.paragraph(textsIn(config_.language).byTouch, x + 12, y + 134, w - 24, 32, {13, BRAND, false, Align::Center}, 1.2f, true);
}

/** L and R go through the pages as in the Bible. */
void App::updateControls() {
    const int step = input_.pressed(KEY_R) ? 1 : input_.pressed(KEY_L) ? PAGES - 1 : 0;
    if (!step) return;
    audio_.play("click");
    controlsPage_ = (controlsPage_ + step) % PAGES;
}

} // namespace gf
