#!/usr/bin/env python3
"""
Converts upstream Dogfield public/ assets into 3DS romfs/ and CIA meta/ assets.
Must be run inside the devkitARM container (needs PIL, ffmpeg, tex3ds).
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
PUBLIC = ROOT / "vendor" / "Dogfield" / "public"
ROMFS = ROOT / "romfs"
META = ROOT / "meta"


def run(cmd, cwd=None):
    subprocess.run(cmd, cwd=cwd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)


def convert_image(src: Path, dst: Path, size: tuple[int, int], mode: str = "RGBA", keep_aspect: bool = True):
    dst.parent.mkdir(parents=True, exist_ok=True)
    with Image.open(src) as img:
        img = img.convert(mode)
        if keep_aspect:
            img.thumbnail(size, Image.Resampling.LANCZOS)
            canvas = Image.new(mode, size, (0, 0, 0, 0) if mode == "RGBA" else (0, 0, 0))
            ox = (size[0] - img.width) // 2
            oy = (size[1] - img.height) // 2
            canvas.paste(img, (ox, oy))
            canvas.save(dst, "PNG")
        else:
            img = img.resize(size, Image.Resampling.LANCZOS)
            img.save(dst, "PNG")


def pack_atlas(entries: list[tuple[str, Path, int, int]], out_t3x: Path, fmt: str, work_dir: Path, sheet_name: str, manifest: dict):
    out_t3x.parent.mkdir(parents=True, exist_ok=True)
    t3s_path = work_dir / f"{sheet_name}.t3s"
    lines = [f"--atlas -f {fmt} -z auto"]
    for idx, (key, png_path, w, h) in enumerate(entries):
        lines.append(str(png_path))
        manifest[key] = {
            "sheet": sheet_name,
            "index": idx,
            "w": w,
            "h": h,
        }
    t3s_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    subprocess.run(["tex3ds", "-i", str(t3s_path), "-o", str(out_t3x)], check=True)


def build_graphics(tmp: Path):
    gfx_dir = ROMFS / "gfx"
    gfx_dir.mkdir(parents=True, exist_ok=True)
    manifest = {}

    # 1. Item cards (64x64 RGBA, max 196 per 1024x1024 atlas)
    items_root = PUBLIC / "images" / "items"
    card_entries = []
    for webp in sorted(items_root.rglob("*.webp")):
        rel = webp.relative_to(PUBLIC / "images").with_suffix("")
        key = rel.as_posix()  # e.g. "items/weapons/wooden-sword"
        png = tmp / "cards" / f"{len(card_entries):04d}.png"
        convert_image(webp, png, (64, 64), "RGBA", keep_aspect=True)
        card_entries.append((key, png, 64, 64))

    chunk_size = 192
    for chunk_idx in range(0, len(card_entries), chunk_size):
        chunk = card_entries[chunk_idx:chunk_idx + chunk_size]
        sheet_name = f"cards_{chunk_idx // chunk_size}"
        pack_atlas(chunk, gfx_dir / f"{sheet_name}.t3x", "rgba8888", tmp, sheet_name, manifest)

    # 2. Guardians (large 160x160, medium 64x52, small 25x20)
    guardian_entries = []
    for sub, sz in [("large", (160, 160)), ("medium", (64, 52)), ("small", (25, 20))]:
        gdir = PUBLIC / "images" / "guardians" / sub
        for webp in sorted(gdir.glob("*.webp")):
            key = f"guardians/{sub}/{webp.stem}"
            png = tmp / "guardians" / f"{sub}_{webp.stem}.png"
            convert_image(webp, png, sz, "RGBA", keep_aspect=True)
            guardian_entries.append((key, png, sz[0], sz[1]))
    pack_atlas(guardian_entries, gfx_dir / "guardians.t3x", "rgba8888", tmp, "guardians", manifest)

    # 3. UI (curses, elements, logo, icon)
    ui_entries = []
    for sub, sz in [("small", (24, 24)), ("medium", (48, 48))]:
        cdir = PUBLIC / "images" / "curses" / sub
        for webp in sorted(cdir.glob("*.webp")):
            key = f"curses/{sub}/{webp.stem}"
            png = tmp / "ui" / f"curse_{sub}_{webp.stem}.png"
            convert_image(webp, png, sz, "RGBA", keep_aspect=True)
            ui_entries.append((key, png, sz[0], sz[1]))

    for webp in sorted((PUBLIC / "images" / "elements").glob("*.webp")):
        key = f"elements/{webp.stem}"
        png = tmp / "ui" / f"elem_{webp.stem}.png"
        convert_image(webp, png, (20, 20), "RGBA", keep_aspect=True)
        ui_entries.append((key, png, 20, 20))

    logo_src = PUBLIC / "images" / "logo.webp"
    logo_png = tmp / "ui" / "logo.png"
    convert_image(logo_src, logo_png, (256, 96), "RGBA", keep_aspect=True)
    ui_entries.append(("logo", logo_png, 256, 96))

    icon_src = PUBLIC / "images" / "icon.webp"
    icon_png = tmp / "ui" / "icon.png"
    convert_image(icon_src, icon_png, (48, 48), "RGBA", keep_aspect=True)
    ui_entries.append(("icon", icon_png, 48, 48))

    pack_atlas(ui_entries, gfx_dir / "ui.t3x", "rgba8888", tmp, "ui", manifest)

    # 4. Screen backdrops (400x240 RGB565)
    screen_entries = []
    for webp in sorted((PUBLIC / "images" / "screens").glob("*.webp")):
        key = f"screens/{webp.stem}"
        png = tmp / "screens" / f"{webp.stem}.png"
        convert_image(webp, png, (400, 240), "RGB", keep_aspect=False)
        screen_entries.append((key, png, 400, 240))
    pack_atlas(screen_entries, gfx_dir / "screens.t3x", "rgb565", tmp, "screens", manifest)

    manifest_path = gfx_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    print(f"Packed {len(manifest)} sprites into {gfx_dir}")


def build_audio():
    audio_out = ROMFS / "audio"
    audio_out.mkdir(parents=True, exist_ok=True)
    mp3s = sorted((PUBLIC / "audio").glob("*.mp3"))
    for mp3 in mp3s:
        wav = audio_out / f"{mp3.stem}.wav"
        if wav.exists() and wav.stat().st_mtime >= mp3.stat().st_mtime:
            continue
        run([
            "ffmpeg", "-y", "-i", str(mp3),
            "-ac", "1", "-ar", "22050", "-sample_fmt", "s16",
            str(wav)
        ])
    print(f"Converted {len(mp3s)} audio files to {audio_out}")


def copy_i18n_and_certs():
    i18n_out = ROMFS / "i18n"
    i18n_out.mkdir(parents=True, exist_ok=True)
    jsons = sorted((PUBLIC / "i18n").glob("*.json"))
    for j in jsons:
        shutil.copy2(j, i18n_out / j.name)

    cert_src = Path("/etc/ssl/certs/ca-certificates.crt")
    if cert_src.exists():
        shutil.copy2(cert_src, ROMFS / "cacert.pem")
    else:
        print("Warning: /etc/ssl/certs/ca-certificates.crt not found", file=sys.stderr)
    print(f"Copied {len(jsons)} i18n files and CA bundle")


def build_meta():
    META.mkdir(parents=True, exist_ok=True)
    # Icon 48x48
    convert_image(PUBLIC / "images" / "icon.webp", META / "icon.png", (48, 48), "RGBA", keep_aspect=True)

    # Banner 256x128: home backdrop + centered logo
    with Image.open(PUBLIC / "images" / "screens" / "home.webp") as bg:
        bg = bg.convert("RGBA").resize((256, 128), Image.Resampling.LANCZOS)
        with Image.open(PUBLIC / "images" / "logo.webp") as logo:
            logo = logo.convert("RGBA")
            logo.thumbnail((220, 96), Image.Resampling.LANCZOS)
            ox = (256 - logo.width) // 2
            oy = (128 - logo.height) // 2
            bg.alpha_composite(logo, (ox, oy))
        bg.convert("RGB").save(META / "banner.png", "PNG")

    # Banner audio (<= 3s, 22050Hz 16-bit PCM WAV)
    start_mp3 = PUBLIC / "audio" / "start-game.mp3"
    run([
        "ffmpeg", "-y", "-i", str(start_mp3),
        "-t", "2.5", "-ac", "1", "-ar", "22050", "-sample_fmt", "s16",
        str(META / "banner.wav")
    ])
    print("Generated meta/icon.png, meta/banner.png, meta/banner.wav")


def main():
    if not PUBLIC.exists():
        print(f"Error: {PUBLIC} does not exist. Clone Dogfield into vendor/Dogfield first.", file=sys.stderr)
        sys.exit(1)
    ROMFS.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmpdir:
        build_graphics(Path(tmpdir))
    build_audio()
    copy_i18n_and_certs()
    build_meta()


if __name__ == "__main__":
    main()
