#!/usr/bin/env python3
"""
Converts upstream Dogfield public/ assets into 3DS romfs/ and CIA meta/ assets.
Must be run inside the devkitARM container (needs PIL, fontTools, Noto Sans CJK, rsvg-convert, ffmpeg, tex3ds, mkbcfnt).
"""

import gzip
import json
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
from pathlib import Path

import build_banner
import build_logo
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageOps

ROOT = Path(__file__).resolve().parent.parent
PUBLIC = ROOT / "vendor" / "Dogfield" / "public"
ROMFS = ROOT / "romfs"
META = ROOT / "meta"

# Icons of the original client (vendor/Dogfield/src/ui/icons.ts), drawn white and tinted at run time.
ICONS = {
    "back": "BACK_ICON", "reference": "REFERENCE_ICON", "settings": "SETTINGS_ICON",
    "target": "TARGET_ARROW", "selection": "SELECTION_ICON", "miracles": "MIRACLES_ICON",
    "swap": "SWAP_ARROW_ICON", "lock": "LOCK_ICON", "language": "LANGUAGE_ICON",
    "ranking": "RANKING_ICON", "muted": "MUTED_ICON", "volume": "HIGH_VOLUME_ICON",
    "close": "CLOSE_ICON", "send": "SEND_ICON", "chat-all": "ALL_CHAT_ICON",
    "chat-team": "TEAM_CHAT_ICON", "chat-hidden": "HIDDEN_CHAT_ICON", "users": "ROOM_USERS_ICON",
    "team/circle": "CIRCLE_ICON", "team/triangle": "TRIANGLE_ICON", "team/square": "SQUARE_ICON",
}
ICON_SIZE = 24
CORNER_RADII = [*range(2, 21), 24, 28, 32, 36]

# Text is drawn from the raster that is nearest to the wanted size, because the 3DS has no mipmaps for fonts.
FONT_WEIGHTS = {"regular": 400, "bold": 700}
FONT_PIXELS = (12, 24)
FONT_RANGES = [(0x20, 0x7E), (0xA0, 0x17F), (0x18F, 0x18F), (0x1E9E, 0x1E9E), (0x400, 0x45F), (0x2010, 0x2027),
               (0x2030, 0x203A), (0x20AC, 0x20AC), (0x20BA, 0x20BA), (0x20BD, 0x20BD), (0x2122, 0x2122), (0x2212, 0x2212)]
# Roboto has no Asian letters. These languages get the ones that their texts use, in their own regional shapes.
ASIAN_FONTS = Path("/usr/share/fonts/opentype/noto")
ASIAN_LANGUAGES = {"ja": 0, "ko": 1, "zh-hans": 2, "zh-hant": 3}  # with the number of the font in the collection
# Those that only this client and the list of open rooms use
OWN_LETTERS = "復帰복귀返回" "付加公衆参参加참접称创招众建募入禁眾進稱與立還"
KANA_AND_PUNCTUATION = [(0x3000, 0x3015), (0x3041, 0x3096), (0x309B, 0x309E), (0x30A1, 0x30FE), (0xFF01, 0xFF5E)]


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


def convert_all(jobs):
    """Runs convert_image for each (args, kwargs); Pillow releases the GIL while it resamples."""
    with ThreadPoolExecutor() as pool:
        for future in [pool.submit(convert_image, *args, **kwargs) for args, kwargs in jobs]:
            future.result()


def pack_atlas(entries: list[tuple[str, Path, int, int]], out_t3x: Path, fmt: str, work_dir: Path, sheet_name: str, manifest: dict,
               border: str = "transparent"):
    out_t3x.parent.mkdir(parents=True, exist_ok=True)
    t3s_path = work_dir / f"{sheet_name}.t3s"
    # The border keeps a scaled sprite from picking up the colours of its neighbours.
    lines = [f"--atlas -f {fmt} -z auto --border {border}"]
    for idx, (key, png_path, w, h) in enumerate(entries):
        lines.append(str(png_path))
        manifest[key] = {
            "sheet": sheet_name,
            "index": idx,
            "w": w,
            "h": h,
        }
    t3s_path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return ["tex3ds", "-i", str(t3s_path), "-o", str(out_t3x)]


def build_icons(tmp: Path) -> list[tuple[str, Path, int, int]]:
    source = (ROOT / "vendor" / "Dogfield" / "src" / "ui" / "icons.ts").read_text(encoding="utf-8")
    out = tmp / "icons"
    out.mkdir(parents=True, exist_ok=True)
    entries = []

    def add(key: str, image: Image.Image):
        png = out / f"{len(entries):03d}.png"
        image.save(png, "PNG")
        entries.append((key, png, *image.size))

    for key, name in ICONS.items():
        match = re.search(rf"export const {name} = (\"(?:[^\"\\]|\\.)*\"|'[^']*')", source)
        if not match:
            raise SystemExit(f"icons.ts has no {name}")
        literal = match.group(1)
        svg = json.loads(literal) if literal[0] == '"' else literal[1:-1]
        svg = re.sub(r' style="[^"]*"', "", svg).replace("currentColor", "#ffffff")
        path = out / "icon.svg"
        path.write_text(svg, encoding="utf-8")
        png = out / "icon.png"
        subprocess.run(["rsvg-convert", "-w", str(ICON_SIZE), "-h", str(ICON_SIZE), "-o", str(png), str(path)], check=True)
        with Image.open(png) as img:
            icon = whiten(img.convert("RGBA"))
        add(f"icons/{key}", icon)
        if key == "target":
            add("icons/target-left", ImageOps.mirror(icon))
        # Teams 2 and 3 have the shapes of teams 1 and 4, turned.
        if key == "team/triangle":
            add("icons/team/triangle-down", icon.rotate(180))
        if key == "team/square":
            big = Image.new("L", (ICON_SIZE * 8, ICON_SIZE * 8), 0)
            m, r = ICON_SIZE * 4, ICON_SIZE * 4 * 0.98
            ImageDraw.Draw(big).polygon([(m, m - r), (m + r, m), (m, m + r), (m - r, m)], fill=255)
            add("icons/team/diamond", from_alpha(big.resize((ICON_SIZE, ICON_SIZE), Image.Resampling.LANCZOS)))

    # A soft cloud, which drifts over the scenery.
    cloud = Image.new("L", (128, 64), 0)
    for x, y, rx, ry, light in [(40, 36, 30, 14, 120), (66, 28, 28, 16, 140), (88, 38, 28, 12, 120), (62, 42, 42, 10, 110)]:
        puff = Image.new("L", cloud.size, 0)
        ImageDraw.Draw(puff).ellipse([x - rx, y - ry, x + rx, y + ry], fill=light)
        cloud = ImageChops.add(cloud, puff.filter(ImageFilter.GaussianBlur(7)))
    add("icons/cloud", from_alpha(cloud))

    # Quarter circles, for smooth rounded rectangles.
    for radius in CORNER_RADII:
        big = Image.new("L", (radius * 8, radius * 8), 0)
        ImageDraw.Draw(big).ellipse([0, 0, radius * 16 - 1, radius * 16 - 1], fill=255)
        top_left = from_alpha(big.resize((radius, radius), Image.Resampling.BOX))
        add(f"corner/{radius}/0", top_left)
        add(f"corner/{radius}/1", ImageOps.mirror(top_left))
        add(f"corner/{radius}/2", ImageOps.flip(top_left))
        add(f"corner/{radius}/3", ImageOps.flip(ImageOps.mirror(top_left)))
    return entries


def from_alpha(alpha: Image.Image) -> Image.Image:
    image = Image.new("RGBA", alpha.size, (255, 255, 255, 0))
    image.putalpha(alpha)
    return image


def whiten(image: Image.Image) -> Image.Image:
    """Transparent pixels must be white too, or scaling darkens the edges."""
    return from_alpha(image.getchannel("A"))


def convert_font(ttf: Path, whitelist: Path, name: str):
    for pixels in FONT_PIXELS:
        font = whitelist.with_name(f"{name}-{pixels}.bcfnt")
        run(["mkbcfnt", "-s", f"{pixels * 72 / 96:g}", "-w", str(whitelist), "-o", str(font), str(ttf)])
        # They are mostly empty: a tenth of the size.
        (ROMFS / "gfx" / f"{font.name}.gz").write_bytes(gzip.compress(font.read_bytes(), 9, mtime=0))


def own_texts(language: str) -> set[str]:
    """The letters of the texts that the sources have in this language, as in {"ko", "..."} or {"ko", {"...", "..."}}."""
    letters = set()
    for source in sorted((ROOT / "src" / "ui").glob("*.cpp")):
        parts = re.split(r'\{"(ja|es|fr|ko|pt|ru|tr|en|zh-hans|zh-hant)", ', source.read_text(encoding="utf-8"))
        for key, text in zip(parts[1::2], parts[2::2]):
            if key == language:
                letters.update("".join(re.findall(r'"((?:[^"\\]|\\.)*)"', text.split("};")[0])))
    return letters


def build_asian_font(tmp: Path, language: str, weight: str) -> str:
    from fontTools import subset
    from fontTools.ttLib import TTFont

    # The names of all languages are in every font, for the list to choose one from.
    texts = PUBLIC / "i18n"
    letters = set((texts / f"{language}.json").read_text(encoding="utf-8")) | set((texts / "en.json").read_text(encoding="utf-8"))
    codepoints = {ord(letter) for letter in letters | set(OWN_LETTERS) | own_texts(language) if ord(letter) >= 0x20}
    for first, last in [*FONT_RANGES[:2], *KANA_AND_PUNCTUATION]:
        codepoints.update(range(first, last + 1))
    font = TTFont(ASIAN_FONTS / f"NotoSansCJK-{weight.title()}.ttc", fontNumber=ASIAN_LANGUAGES[language])
    codepoints &= set(font.getBestCmap())
    subsetter = subset.Subsetter(subset.Options(layout_features=[], hinting=False, desubroutinize=True))
    subsetter.populate(unicodes=codepoints)
    subsetter.subset(font)
    path, whitelist = tmp / f"{language}-{weight}.otf", tmp / f"{language}-{weight}.txt"
    font.save(path)
    whitelist.write_text("\n".join(hex(c) for c in sorted(codepoints)), encoding="utf-8")
    convert_font(path, whitelist, f"{language}-{weight}")
    return f"{language} {len(codepoints)}"


def build_fonts(tmp: Path):
    from fontTools.ttLib import TTFont
    from fontTools.varLib import instancer

    codepoints = sorted({c for first, last in FONT_RANGES for c in range(first, last + 1)})
    whitelist = tmp / "codepoints.txt"
    whitelist.write_text("\n".join(hex(c) for c in codepoints), encoding="utf-8")
    metrics = {}
    for name, weight in FONT_WEIGHTS.items():
        font = TTFont(PUBLIC / "fonts" / "roboto-android.woff2")
        available = font.getBestCmap()
        instancer.instantiateVariableFont(font, {"wght": weight}, inplace=True)
        font.flavor = None
        ttf = tmp / f"{name}.ttf"
        font.save(ttf)
        metrics[name] = [c for c in codepoints if c in available]
        convert_font(ttf, whitelist, name)
    with ProcessPoolExecutor() as pool:
        jobs = [pool.submit(build_asian_font, tmp, language, weight) for language in ASIAN_LANGUAGES for weight in FONT_WEIGHTS]
        print("Converted Asian fonts:", ", ".join(sorted({job.result() for job in jobs})))
    print(f"Converted {len(metrics)} font weights with {len(metrics['regular'])} characters")


def build_graphics(tmp: Path):
    gfx_dir = ROMFS / "gfx"
    gfx_dir.mkdir(parents=True, exist_ok=True)
    manifest = {}
    packs = []

    # 1. Item cards (64x64 RGBA, max 196 per 1024x1024 atlas)
    items_root = PUBLIC / "images" / "items"
    card_entries = []
    jobs = []
    for webp in sorted(items_root.rglob("*.webp")):
        rel = webp.relative_to(PUBLIC / "images").with_suffix("")
        key = rel.as_posix()  # e.g. "items/weapons/wooden-sword"
        png = tmp / "cards" / f"{len(card_entries):04d}.png"
        jobs.append(((webp, png, (64, 64), "RGBA"), {"keep_aspect": True}))
        card_entries.append((key, png, 64, 64))
    convert_all(jobs)

    chunk_size = 192
    for chunk_idx in range(0, len(card_entries), chunk_size):
        chunk = card_entries[chunk_idx:chunk_idx + chunk_size]
        sheet_name = f"cards_{chunk_idx // chunk_size}"
        packs.append(pack_atlas(chunk, gfx_dir / f"{sheet_name}.t3x", "rgba8888", tmp, sheet_name, manifest, border="edge"))

    # 2. Guardians (large 160x160, medium 64x52, small 25x20)
    guardian_entries = []
    for sub, sz in [("large", (160, 160)), ("medium", (64, 52)), ("small", (25, 20))]:
        gdir = PUBLIC / "images" / "guardians" / sub
        for webp in sorted(gdir.glob("*.webp")):
            key = f"guardians/{sub}/{webp.stem}"
            png = tmp / "guardians" / f"{sub}_{webp.stem}.png"
            convert_image(webp, png, sz, "RGBA", keep_aspect=True)
            guardian_entries.append((key, png, sz[0], sz[1]))
    packs.append(pack_atlas(guardian_entries, gfx_dir / "guardians.t3x", "rgba8888", tmp, "guardians", manifest))

    # 3. UI (curses, elements, logo, icon)
    ui_entries = build_icons(tmp)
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

    packs.append(pack_atlas(ui_entries, gfx_dir / "ui.t3x", "rgba8888", tmp, "ui", manifest))

    # 4. Screen backdrops (400x240 RGB888, cropped instead of stretched)
    screen_entries = []
    for webp in sorted((PUBLIC / "images" / "screens").glob("*.webp")):
        key = f"screens/{webp.stem}"
        png = tmp / "screens" / f"{webp.stem}.png"
        png.parent.mkdir(parents=True, exist_ok=True)
        with Image.open(webp) as img:
            ImageOps.fit(img.convert("RGB"), (400, 240), Image.Resampling.LANCZOS).save(png, "PNG")
        screen_entries.append((key, png, 400, 240))
    packs.append(pack_atlas(screen_entries, gfx_dir / "screens.t3x", "rgb888", tmp, "screens", manifest))

    with ThreadPoolExecutor() as pool:
        list(pool.map(run, packs))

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

    build_banner.build(META / "banner.cgfx")
    build_logo.build(META / "logo.lz")

    # Banner audio (<= 3s, 22050Hz 16-bit PCM WAV)
    start_mp3 = PUBLIC / "audio" / "start-game.mp3"
    run([
        "ffmpeg", "-y", "-i", str(start_mp3),
        "-t", "2.5", "-ac", "2", "-ar", "22050", "-sample_fmt", "s16",
        str(META / "banner.wav")
    ])
    print("Generated meta/icon.png, meta/banner.wav")


def main():
    if not PUBLIC.exists():
        print(f"Error: {PUBLIC} does not exist. Clone Dogfield into vendor/Dogfield first.", file=sys.stderr)
        sys.exit(1)
    ROMFS.mkdir(parents=True, exist_ok=True)
    steps = {
        "graphics": build_graphics,
        "fonts": build_fonts,
        "audio": lambda _: build_audio(),
        "texts": lambda _: copy_i18n_and_certs(),
        "meta": lambda _: build_meta(),
    }
    names = sys.argv[1:] or list(steps)
    if unknown := [name for name in names if name not in steps]:
        raise SystemExit(f"Unknown step {unknown[0]}; there are {', '.join(steps)}")
    (ROMFS / "gfx").mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmpdir:
        for name in names:
            steps[name](Path(tmpdir))


if __name__ == "__main__":
    main()
