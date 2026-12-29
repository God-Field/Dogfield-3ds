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
        "手札の中を移動", "カードを選ぶ・戻す", "決定・買う・もう一度遊ぶ", "手札に戻る・買わない", "ほかの敵をねらう", "手札 / 預言者とチャット", "戦いをやめる",
        "オレンジの枠を動かす", "枠の中のボタンを押す", "戻る", "戦いを始める", "前・次のモード", "3Dのオン・オフ", "ゲームを終了（最初の画面）",
        "項目を選ぶ", "絵を3Dで回す", "前・次のページ", "閉じる",
        "再生・一時停止", "前・次のターン", "速さを変える", "だれの手札を見るか選ぶ", "手札 / 預言者"}},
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
        "손패에서 이동", "카드 선택 / 되돌리기", "결정 / 구매 / 다시 하기", "손패로 돌아가기 / 구매하지 않기", "다른 적 조준", "손패 / 예언자와 채팅", "배틀 나가기",
        "주황색 테두리 이동", "테두리 안의 버튼 누르기", "뒤로", "배틀 시작하기", "이전 / 다음 모드", "3D 켜기 / 끄기", "게임 종료 (첫 화면)",
        "항목 선택", "그림을 3D로 돌리기", "이전 / 다음 페이지", "닫기",
        "재생 / 일시 정지", "이전 / 다음 턴", "속도 변경", "누구의 손패를 볼지 선택", "손패 / 예언자"}},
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
        "在手牌中移动", "选择或放回卡牌", "确定 / 购买 / 再玩一次", "返回手牌 / 不买", "瞄准其他敌人", "手牌 / 预言者和聊天", "离开战斗",
        "移动橙色框", "按下框中的按钮", "返回", "开始游戏", "上一个或下一个模式", "打开或关闭3D", "退出游戏（首个画面）",
        "选择条目", "以3D转动图片", "上一页或下一页", "关闭",
        "播放或暂停", "上一回合或下一回合", "改变速度", "选择显示谁的手牌", "手牌 / 预言者"}},
    {"zh-hant", {"操作說明", "所有操作也可以用觸控完成。",
        "戰鬥", "選單", "重播",
        "在手牌中移動", "選擇或放回卡牌", "確定 / 購買 / 再玩一次", "返回手牌 / 不買", "瞄準其他敵人", "手牌 / 預言者和聊天", "離開戰鬥",
        "移動橙色框", "按下框中的按鈕", "返回", "開始遊戲", "上一個或下一個模式", "開啟或關閉3D", "退出遊戲（首個畫面）",
        "選擇條目", "以3D轉動圖片", "上一頁或下一頁", "關閉",
        "播放或暫停", "上一回合或下一回合", "改變速度", "選擇顯示誰的手牌", "手牌 / 預言者"}},
};

const ControlTexts& textsIn(const std::string& language) {
    const auto texts = TEXTS.find(language);
    return texts == TEXTS.end() ? TEXTS.at("en") : texts->second;
}

/** Some buttons of the console, with a space between them, and what they do. */
struct ControlRow { const char* keys; std::string label; };

constexpr int PAGES = 4;

} // namespace

std::string App::controlsLabel() const { return textsIn(config_.language).controls; }

/** Returns the width. Pads name the arms that are lit: "pad", "pad-x" and "pad-y". */
float App::drawKey(const std::string& key, float x, float y, float size) {
    if (key.rfind("pad", 0) == 0) {
        const float arm = std::round(size / 3), length = arm * 3;
        const bool isAcross = key != "pad-y", isUpright = key != "pad-x";
        const uint32_t dim = rgb(0xb4bab8);
        // The arms that are meant lie on top.
        paint_.round(x, y + arm, length, arm, 2, isAcross ? TEXT : dim);
        paint_.round(x + arm, y, arm, length, 2, isUpright ? TEXT : dim);
        if (!isUpright) paint_.round(x, y + arm, length, arm, 2, TEXT);
        return length;
    }
    if (key == "circle") {
        paint_.round(x, y, size, size, size / 2, rgb(0xb4bab8));
        paint_.round(x + 3, y + 3, size - 6, size - 6, size / 2 - 3, TEXT);
        return size;
    }
    // The colours that the letters have on the console
    static const std::map<std::string, uint32_t> letters = {{"A", rgb(0xd93a3a)}, {"B", rgb(0xd99a00)}, {"X", rgb(0x2f73d0)}, {"Y", rgb(0x2f9e4c)}};
    const auto letter = letters.find(key);
    if (letter != letters.end()) {
        paint_.round(x, y, size, size, size / 2, letter->second);
        paint_.text(key, x, y, size, size, {size * 0.72f, rgb(0xffffff), true, Align::Center});
        return size;
    }
    const float letterSize = size * (key.size() > 2 ? 0.52f : 0.64f);
    const float width = std::max(size * 1.3f, std::round(paint_.width(key, letterSize, true) + size * 0.6f));
    paint_.round(x, y, width, size, key.size() > 2 ? size / 2 : 5, TEXT);
    paint_.text(key, x, y, width, size, {letterSize, rgb(0xffffff), true, Align::Center});
    return width;
}

std::string App::controlsPageName(int page) const {
    const ControlTexts& texts = textsIn(config_.language);
    return page == 0 ? texts.battle : page == 1 ? texts.menus : page == 2 ? i18n_.reference("reference") : texts.replays;
}

void App::renderTopControls() {
    const ControlTexts& t = textsIn(config_.language);
    const std::string bible = i18n_.reference("reference");
    std::vector<ControlRow> rows;
    if (controlsPage_ == 0) rows = {{"pad", t.moveInHand}, {"A", t.chooseCard}, {"X", t.submit}, {"B", t.backToHand}, {"L R", t.aim}, {"ZL ZR", t.handOrPlayers}, {"Y", bible}, {"START", t.leaveBattle}};
    else if (controlsPage_ == 1) rows = {{"pad", t.moveFrame}, {"A", t.press}, {"B", t.back}, {"X", t.start}, {"L R", t.modes}, {"Y", bible}, {"SELECT", t.depth}, {"START", t.exit}};
    else if (controlsPage_ == 2) rows = {{"pad", t.chooseEntry}, {"circle", t.turnCard}, {"L R", t.turnPage}, {"B Y", t.close}};
    else rows = {{"A X", t.play}, {"pad-x", t.jump}, {"pad-y", t.speed}, {"L R", t.whoseHand}, {"ZL ZR", t.handOrRoster}, {"Y", bible}, {"B", t.back}};

    paint_.rect(-8, 0, 416, 240, CREAM);
    drawTitleBar(t.controls, controlsPageName(controlsPage_));
    paint_.setDepth(0.2f);
    // Short pages have the same rows, so that nothing jumps.
    const float step = 26, size = 18;
    float y = 27;
    for (const ControlRow& row : rows) {
        paint_.round(12, y, 376, step - 3, 6, MINT_PALE);
        std::vector<std::string> keys;
        for (const char* at = row.keys; *at; ++at) {
            if (at == row.keys || *at == ' ') keys.emplace_back();
            if (*at != ' ') keys.back() += *at;
        }
        float x = 20;
        for (const std::string& key : keys) x += drawKey(key, x, y + 3, size) + 5;
        paint_.text(row.label, 96, y, 284, step - 3, {15, TEXT, true});
        y += step;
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
