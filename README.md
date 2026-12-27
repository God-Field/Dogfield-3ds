# God Field 3DS

A native C++17 Nintendo (New) 3DS client port of [God-Field/Dogfield](https://github.com/God-Field/Dogfield), using the original Dogfield assets, dual-screen layout, 2.5D stereoscopic 3D cards & battle effects, and supporting both **official `godfield.net`** and **custom/local Dogfield servers**.

## Features

- **Dual Server Support**:
  - **Official `godfield.net`**: Anonymous Firebase Auth + Cloud Functions + Firestore REST polling.
  - **Custom / Local Dogfield Server**: HTTP/JSON + real-time Server-Sent Events (`/api/watch` with automatic `reopen` presence handling).
- **2.5D Stereoscopic 3D Top Screen**:
  - Layered stereo parallax (`z`-depth separation controlled by the 3D slider) plus real perspective-tilted 3D card and guardian rendering via `citro3d` + a custom PICA200 vertex shader (`shaders/card3d.v.pica`).
- **Dual-Screen Controls**:
  - Full touchscreen + physical button support (D-Pad, `A`/`B`/`X`/`Y`, `L`/`R` target cycling, `ZL`/`ZR` tab switching, `SELECT` 3D depth toggle, native 3DS software keyboard for names, passwords, URLs, and chat).
- **All Vanilla Modes & Reference**:
  - Training, Royal Duel (with rating & top rankings), Private Rooms (teams, lock, tiebreak GF, shuffle, chat), Bible card/curse/element/guardian reference, Settings, and all 10 upstream languages.
- **Mod-Ready Data Architecture**:
  - Item catalog, rules, translations, and sprite manifest (`romfs/gfx/manifest.json`) are data-driven to support future mod content.

## Controls

| Input | Action |
| --- | --- |
| **Touchscreen** | Tap buttons, cards, roster targets; drag to scroll |
| **D-Pad** | Navigate menus / move card cursor in hand |
| **A** | Confirm / Select or toggle card |
| **B** | Back / Close modal / Leave lobby |
| **X** | Submit command / Start game (room owner) |
| **Y** | Open / Close Bible reference |
| **L / R** | Cycle enemy target (in battle) or Bible category |
| **ZL / ZR** | Switch bottom battle tabs (`Hand` / `Roster` / `Chat`) |
| **SELECT** | Quick-toggle 3D depth |
| **START** | Exit app (Home) / Leave battle |

## Building (Podman + devkitARM)

1. Clone upstream Dogfield into `vendor/Dogfield`:
   ```sh
   git clone --depth=1 https://github.com/God-Field/Dogfield.git vendor/Dogfield
   ```
2. Build the Podman builder image (`devkitARM`, `3ds-curl`, `3ds-mbedtls`, `3ds-zlib`, `makerom`, `bannertool`):
   ```sh
   ./scripts/build-image.sh
   ```
3. Convert assets, run native unit tests, and build `.3dsx` + `.cia`:
   ```sh
   ./scripts/build.sh "python3 tools/build_assets.py && make test && make all"
   ```

Artifacts are written to:
- `build/godfield-3ds.3dsx` (copy to `sdmc:/3ds/godfield-3ds/godfield-3ds.3dsx` for Homebrew Launcher)
- `build/godfield-3ds.cia` (install with FBI)

## Notes

- **Audio**: Sound effects use `ndsp` hardware audio. Make sure `dspfirm.cdc` is dumped on your 3DS (e.g., via Rosalina menu -> Miscellaneous -> Dump DSP firmware). If `dspfirm.cdc` is missing, the game still runs silently without crashing.
- **Save Data**: Settings and per-server account tokens are stored in `sdmc:/3ds/godfield-3ds/config.json` and `accounts.json`.
