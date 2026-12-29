# God Field 3DS

A native C++20 Nintendo (New) 3DS client for [God-Field/Dogfield](https://github.com/God-Field/Dogfield). It looks and plays like the original client (`modern/` in that repository), laid out for two screens, and supports both **official `godfield.net`** and **custom/local Dogfield servers**.

## Features

- **Dual Server Support**:
  - **Official `godfield.net`**: Anonymous Firebase Auth + Cloud Functions + Firestore REST polling.
  - **Custom / Local Dogfield Server**: HTTP/JSON + real-time Server-Sent Events (`/api/watch` with automatic `reopen` presence handling).
- **The original look on two screens**:
  - The top screen is the battle board: cards, attack and defense panels, fighters, floating effects, scenery that follows fog and guardians, and guardian summonings. The bottom screen holds your hand, the commands, the roster and the chat.
  - Battle events follow the original's timing and order. Recorded battles check them against the server's own state.
- **Stereoscopic 3D**: layers at different depths, controlled by the 3D slider, plus guardians, the logo and the game modes turning in real perspective (`shaders/card3d.v.pica`).
- **Dual-Screen Controls**: everything works by touch, and by buttons where the table below lists them. Names, passwords, addresses and chat use the system keyboard.
- **Open Melee**: on Dogfield servers with the [mod](https://github.com/God-Field/Dogfield-mods) of that name, the menu has its list of open rooms. The app asks each server for its mods (`/mods.json`) and only shows modes that are there.
- **Tournament**: with the mod of that name, up to 16 players (computers fill in) play a knockout. Rooms have the bracket, a Ready button and the countdown to the next battle; your own battle opens by itself, and those of others can be watched. The side chats of contestants and watchers are not there.
- **Replays**: with the mod of that name, the menu lists the finished battles of the server, and a battle or tournament room has a Replay button at its end. Play, pause, jump to any turn, go up to 4x as fast, and look into the hand of any player. Saving a replay to a file and opening one is not possible here.
- **All Vanilla Modes & Reference**:
  - Training, Royal Duel (with rating & top rankings), Private Rooms (teams, lock, tiebreak GF, shuffle, chat), Bible card/curse/element/guardian reference, Settings, and all 10 upstream languages, with bundled fonts for Japanese, Korean and Chinese.
  - The card under the cursor is shown large on the top screen. Hands of any size fit (18 cards by default, up to 99 by room rules), and Discard is a button of its own. Gifts drop in, open, and slide to their sorted place. Targets can be tapped under the hand.
  - **Battle motion** in Settings: attacks lean in, hits push back and heavy damage shakes the board. Off keeps the board calm; the timing is the same.
  - **Controls** in Settings shows pictures of the screens, with a line from every button to what it does, in all 10 languages.
- **Cards of mods**: rooms can have cards, curses, elements, guardians and categories of [mods](https://github.com/God-Field/Dogfield-mods), and changes to the original cards. They come from `/mods.json` and from the setup of the room, are in the Bible while the room has them, and get their pictures from the server. Until a picture is there, the card has its first letter. What a mod does in its own `client.tsx` does not exist here, except for the Moon Amulet, which can be used on the dead, and the lightning of Storm.
- **HOME Menu**: the `.cia` has a moving 3D banner, where cards circle around the logo (`tools/build_banner.py`), and a start logo of its own (`tools/build_logo.py`).
- **Mod-Ready Data Architecture**:
  - Item catalog, rules, translations, and sprite manifest (`romfs/gfx/manifest.json`) are data-driven to support future mod content.

## Installing

Take one of the files of the [latest release](https://github.com/God-Field/Dogfield-3ds/releases/latest), for a 3DS with custom firmware:

- `godfield-3ds.cia`: install it with FBI. The game is then in the HOME Menu.
- `godfield-3ds.3dsx`: copy it to `sdmc:/3ds/` and start it from the Homebrew Launcher.

## Controls

| Input | Action |
| --- | --- |
| **Touchscreen** | Tap buttons, cards and fighters; drag to scroll, or to slide to the next mode |
| **D-Pad / Circle Pad** | Slide to the next mode, move the focus, or the cursor in the hand (and with the D-Pad in the Bible) |
| **Circle Pad in the Bible** | Turn the card or the guardian in 3D |
| **Touch a card** | A short tap chooses it. Hold it, or slide over the hand, to read it on the top screen |
| **D-Pad + A** | Outside of the hand, an orange frame goes from button to button, and A presses it. This works in every menu, in Settings, in rooms, in the roster and in Exchange, where holding A repeats |
| **A** | Confirm / choose or put back a card |
| **B** | Back / close a sheet / return to the hand / do not buy an offer |
| **X** | Submit the command / buy an offer / start the game (room owner) / start again after a battle |
| **Y** | Open or close the Bible |
| **L / R** | Slide to the next mode / aim at the previous or next enemy / change the Bible page |
| **ZL / ZR** | Show the hand / the roster and the chat |
| **In a replay** | A or X plays and pauses, left and right jump a turn, up and down change the speed, L and R choose whose hand is shown, B goes back |
| **In a tournament** | X is Ready. In a battle, the bracket is behind its icon in the top bar |
| **SELECT** | Turn 3D depth on or off (outside of rooms) |
| **START** | Exit (Home) / leave the battle |

## Building (Podman + devkitARM)

1. Clone upstream Dogfield into `vendor/Dogfield`:
   ```sh
   git clone --depth=1 https://github.com/God-Field/Dogfield.git vendor/Dogfield
   ```
2. Build the Podman builder image (`devkitARM`, Noto Sans CJK, `3ds-curl`, `3ds-mbedtls`, `3ds-zlib`, `makerom`, `bannertool`):
   ```sh
   ./scripts/build-image.sh
   ```
3. Convert assets (sprites, sounds, texts and font subsets), run native unit tests, and build `.3dsx` + `.cia`:
   ```sh
   ./scripts/build.sh "python3 tools/build_assets.py && make test && make all"
   ```

Artifacts are written to:
- `build/godfield-3ds.3dsx` (copy to `sdmc:/3ds/godfield-3ds/godfield-3ds.3dsx` for Homebrew Launcher)
- `build/godfield-3ds.cia` (install with FBI)

## Tests

`make test` (inside the builder image) runs three programs on the PC:

- `tests/test_core.cpp`: the catalog, texts, rules and settings.
- `tests/test_replay.cpp`: replays the battles in `tests/games/games.json` from every seat, pressing the recorded cards, and compares the client with the server after each update.
- `tests/test_recording.cpp`: plays the same battles as replays, with jumps to other turns and players.

To record other battles, run this with a Dogfield checkout that has its packages installed:

```sh
npx tsx tools/record_games.mjs <Dogfield> <output.json> 1-60
build/test_replay <output.json>
```

For longer runs against a checkout of Dogfield whose dependencies are installed:

- `tools/play_games.mjs` lets the client play random commands in every seat against the server's engine, with lost connections and missed updates. Build `tests/test_play.cpp` like the other tests first, then `npx tsx tools/play_games.mjs <Dogfield> 1-100 build/test_play`. Anything the server refuses or shows differently is printed. With `MODS=moon-amulet,storm` before it, these mods of the checkout are on, and `MODE` picks another mode than `private`.
- `make monkey` builds `build/monkey/godfield-3ds.3dsx`, the whole app pressing random buttons by itself until you press START, to leave running in an emulator or on a 3DS. It only plays on a Dogfield server, the one of its settings or of `3dslink <file> http://<server>:<port>`, and has its own settings in `sdmc:/3ds/godfield-3ds/monkey/`.
- `make monkey-small` builds the same in `build/small` without pictures and sounds, to send over a bad connection. It takes them from a whole app in `sdmc:/3ds/godfield-3ds.3dsx`.
- `make log` builds the normal app in `build/log`, and `make log-small` one without pictures and sounds in `build/log-small`. Both tell about frame times, memory and errors on port 17492, for example to `nc <3DS> 17492`.
- `tools/bad_network.mjs` stands between the app and a test server, and refuses, loses and delays requests.

## Notes

- **Audio**: Sound effects use `ndsp` hardware audio. Make sure `dspfirm.cdc` is dumped on your 3DS (e.g., via Rosalina menu -> Miscellaneous -> Dump DSP firmware). If `dspfirm.cdc` is missing, the game still runs silently without crashing.
- **Save Data**: Settings and per-server account tokens are stored in `sdmc:/3ds/godfield-3ds/config.json` and `accounts.json`. The second has the keys to your accounts, so do not share it.
- **Names**: a server lets nobody into a room where somebody has the same name. Use another one on the 3DS than in your browser.

## Credits

This is a fan project without any tie to the makers of God Field. The pictures, sounds and texts of the game are not in this repository: `tools/build_assets.py` takes them from your clone of [Dogfield](https://github.com/God-Field/Dogfield), whose client this one follows.

`third_party/` has [JSON for Modern C++](https://github.com/nlohmann/json) (MIT), [stb_image](https://github.com/nothings/stb) (MIT or public domain), the library of [pycgfx](https://github.com/skyfloogle/pycgfx) (MIT), which writes the banner,, the "Homebrew" start logo of [makerom](https://github.com/3DSGuy/Project_CTR) (MIT), whose animation the start logo uses, and simplewebp by Miku AuahDark (BSD, with code of Google's libwebp). Their licenses are with the files.
