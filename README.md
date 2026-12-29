# God Field 3DS

A native Nintendo 3DS client for God Field. It plays on [godfield.net](https://godfield.net) and on [Dogfield](https://github.com/God-Field/Dogfield) servers.

<p align="center">
  <img src="docs/menu.png" width="24%" alt="The menu of game modes">
  <img src="docs/battle.png" width="24%" alt="A battle">
  <img src="docs/bible.png" width="24%" alt="The Bible">
  <img src="docs/controls.png" width="24%" alt="The Controls page">
</p>

## Features

- Training, Royal Duel and Hidden Melee, on two screens and in stereoscopic 3D
- Open Melee, Tournament, Replays and added cards on servers with those [mods](https://github.com/God-Field/Dogfield-mods)
- The Bible, chat, and all 10 languages of the original
- Everything works by touch, and nearly everything by buttons: see **Settings > Controls** in the game

## Installing

You need a 3DS with custom firmware and a file of the [latest release](https://github.com/God-Field/Dogfield-3ds/releases/latest):

- `godfield-3ds.cia`: install it with FBI. The game is then in the HOME Menu.
- `godfield-3ds.3dsx`: copy it to `sdmc:/3ds/` and start it from the Homebrew Launcher.

Good to know:

- **No sound?** Dump the DSP firmware once: Rosalina menu > Miscellaneous.
- **Cannot join a room?** Use another name than anybody else there, also than your own in a browser.
- `sdmc:/3ds/godfield-3ds/accounts.json` has the keys to your accounts. Do not share it.

## Building

With Podman:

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

The files are then in `build/`. How to test: [docs/testing.md](docs/testing.md).

## Credits

This is a fan project without any tie to the makers of God Field. Apart from the screenshots, the pictures, sounds and texts of the game are not in this repository: `tools/build_assets.py` takes them from your clone of [Dogfield](https://github.com/God-Field/Dogfield), whose client this one follows.

`third_party/` has [JSON for Modern C++](https://github.com/nlohmann/json) (MIT), [stb_image](https://github.com/nothings/stb) (MIT or public domain), the library of [pycgfx](https://github.com/skyfloogle/pycgfx) (MIT), which writes the banner, the "Homebrew" start logo of [makerom](https://github.com/3DSGuy/Project_CTR) (MIT), whose animation the start logo uses, and simplewebp by Miku AuahDark (BSD, with code of Google's libwebp). Their licenses are with the files.
