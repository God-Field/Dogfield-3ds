# Tests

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
