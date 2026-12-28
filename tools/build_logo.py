#!/usr/bin/env python3
"""The picture that the console shows while the game loads: the logo of God Field between falling cards.

It is the "Homebrew" logo of makerom with other pictures. Its layouts and animations stay as they are, apart from a few
numbers. The compressed file may have at most 8 KB.

After the archive comes its HMAC-SHA256. The HOME Menu crashes when it is wrong, so the logo is only made with the right key
in meta/logo.key (32 bytes). It is a part of the HOME Menu, which tools/read_logo_key.py reads from a console, and not in this
repository. Without it, the CIA gets the logo of makerom.
"""
import hashlib
import hmac
import re
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent.parent
BASE = ROOT / "third_party" / "homebrew_logo" / "logo.lz"
KEY = ROOT / "meta" / "logo.key"
KEY_HASH = "001ecefbf56f3614a21532391a7e303cc62a054f5c7bbbf92a97f9c62443ad15" # SHA-256, as in other projects with own logos
MAX_SIZE, SIGNATURE_SIZE = 0x2000, 32
LOGO_SCALE = 1.25
LOGO_SIZE = (256, 64)
SKY, SEA, CREST = (6, 52, 40), (10, 78, 56), (34, 128, 88)
MODIFIERS = [(2, 8), (5, 17), (9, 29), (13, 42), (18, 60), (24, 80), (33, 106), (47, 183)]


def unpack(data):
    """LZ11"""
    size, at, out = int.from_bytes(data[1:4], "little"), 4, bytearray()
    while len(out) < size:
        flags = data[at]
        at += 1
        for bit in range(7, -1, -1):
            if len(out) >= size:
                break
            if not flags >> bit & 1:
                out.append(data[at])
                at += 1
                continue
            kind = data[at] >> 4
            extra = {0: 1, 1: 2}.get(kind, 0)
            value = int.from_bytes(data[at:at + 2 + extra], "big")
            at += 2 + extra
            length = (value >> 12) - (1 << 28 if kind == 1 else 0) + {0: 0x11, 1: 0x111}.get(kind, 1)
            if kind == 1:
                length = (value >> 12 & 0xFFFF) + 0x111
            for _ in range(length):
                out.append(out[-(value & 0xFFF) - 1])
    return bytes(out)


def pack(data):
    """LZ11 with the cheapest choice of all copies"""
    size, table, best = len(data), {}, [None] * len(data)
    for i in range(size - 2):
        places = table.setdefault(data[i:i + 3], [])
        length, place = 0, 0
        for j in reversed(places):
            if i - j > 0x1000:
                break
            if i - j < 2: # the logo of makerom never copies from the byte before, so it may not work
                continue
            if length and data[j:j + length + 1] != data[i:i + length + 1]:
                continue
            n = length
            while i + n < size and n < 0x4000 and data[j + n] == data[i + n]:
                n += 1
            if n > length:
                length, place = n, i - j
            if n >= 0x1000:
                break
        places.append(i)
        best[i] = (length, place)
    cost, step = [0] * (size + 1), [1] * size
    for i in range(size - 1, -1, -1):
        cost[i] = cost[i + 1] + 9
        length = best[i][0] if best[i] else 0
        for n in (range(3, length + 1) if length < 300 else [*range(3, 280), length]):
            here = cost[i + n] + 1 + 8 * (2 if n <= 0x10 else 3 if n <= 0x110 else 4)
            if here < cost[i]:
                cost[i], step[i] = here, n
    out, i = bytearray(b"\x11" + size.to_bytes(3, "little")), 0
    while i < size:
        flags, body = 0, b""
        for bit in range(7, -1, -1):
            if i >= size:
                break
            n = step[i]
            if n == 1:
                body += data[i:i + 1]
            else:
                flags, back = flags | 1 << bit, best[i][1] - 1
                if n <= 0x10:
                    body += ((n - 1) << 12 | back).to_bytes(2, "big")
                elif n <= 0x110:
                    body += ((n - 0x11) << 12 | back).to_bytes(3, "big")
                else:
                    body += (1 << 28 | (n - 0x111) << 12 | back).to_bytes(4, "big")
            i += n
        out += bytes([flags]) + body
    return bytes(out)


def encode_block(pixels):
    """The best ETC1 block (without the kind that stores differences) for 4x4 colours, as [y][x]"""
    best = None
    for flip in (0, 1):
        head, low, error = flip, 0, 0
        for half in (0, 1):
            places = [(x, y) for x in range(4) for y in range(4) if (y if flip else x) // 2 == half]
            colors = np.array([pixels[y][x] for x, y in places], float)
            base = np.clip(np.round(colors.mean(0) / 17), 0, 15).astype(int)
            choice = None
            for table, (small, big) in enumerate(MODIFIERS):
                steps = np.array([small, big, -small, -big])
                shown = np.clip(base[None] * 17 + steps[:, None], 0, 255)
                errors = ((colors[:, None] - shown[None]) ** 2).sum(2)
                picks = errors.argmin(1)
                total = errors.min(1).sum()
                if choice is None or total < choice[0]:
                    choice = total, table, picks
            error += choice[0]
            for shift, value in zip((28, 20, 12), base):
                head |= int(value) << shift - 4 * half
            head |= choice[1] << (2 if half else 5)
            for (x, y), pick in zip(places, choice[2]):
                low |= (int(pick) & 1) << x * 4 + y | (int(pick) >> 1) << x * 4 + y + 16
        if best is None or error < best[0] * 0.97:
            best = error, head << 32 | low
    return struct.pack("<Q", best[1])


def encode(image):
    pixels, known, out = np.array(image.convert("RGB")), {}, b""
    for y in range(0, image.height, 8):
        for x in range(0, image.width, 8):
            for dx, dy in ((0, 0), (4, 0), (0, 4), (4, 4)):
                block = pixels[y + dy:y + dy + 4, x + dx:x + dx + 4]
                key = block.tobytes()
                if key not in known:
                    known[key] = encode_block(block)
                out += known[key]
    return out


def draw_logo():
    """The red of a pixel is also how solid it is, so the colours are brighter where they let something through."""
    with Image.open(ROOT / "vendor/Dogfield/public/images/logo.webp") as image:
        image = image.convert("RGBA")
        image = image.crop(image.getchannel("A").getbbox())
        image.thumbnail((LOGO_SIZE[0], LOGO_SIZE[1] - 2), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", LOGO_SIZE)
    canvas.paste(image, ((LOGO_SIZE[0] - image.width) // 2, (LOGO_SIZE[1] - image.height) // 2))
    pixels = np.array(canvas).astype(float) / 255
    behind = np.array(SKY) / 510 + np.array(SEA) / 510
    wanted = pixels[..., :3] * pixels[..., 3:] + behind * (1 - pixels[..., 3:])
    solid = np.sqrt(np.clip(wanted[..., 0] - behind[0], 0, 1))
    solid[(pixels[..., 3] < 0.1) | (solid < 0.12)] = 0
    out = np.zeros_like(wanted)
    shown = solid > 0
    for channel in (1, 2):
        out[..., channel][shown] = (wanted[..., channel][shown] - (1 - solid[shown]) * behind[channel]) / solid[shown]
    out[..., 0] = solid
    return Image.fromarray((np.clip(out, 0, 1) * 255).round().astype("uint8"))


def draw_cards():
    """Their brightness is how solid they are."""
    image = Image.new("RGB", (256, 256))
    draw = ImageDraw.Draw(image)
    for x, y in ((24, 16), (120, 40), (200, 8), (72, 88), (168, 104), (16, 144), (112, 168), (208, 176), (56, 208)):
        draw.rounded_rectangle((x, y, x + 23, y + 31), 4, (40, 40, 40), (92, 92, 92), 2)
        draw.polygon(((x + 11.5, y + 8), (x + 17, y + 15.5), (x + 11.5, y + 23), (x + 6, y + 15.5)), (92, 92, 92))
    return image


def draw_waves():
    """Drawn larger, for smooth edges"""
    image = Image.new("RGB", (1024, 256), SKY)
    draw = ImageDraw.Draw(image)
    for x in range(1024):
        y = 150 + 44 * np.sin(2 * np.pi * x / 1024)
        draw.line((x, y, x, 255), SEA)
        draw.line((x, y, x, y + 7), CREST)
    return image.resize((256, 64), Image.Resampling.BOX)


def files_of(darc):
    table, length, _ = struct.unpack_from("<III", darc, 0x10)
    count = struct.unpack_from("<I", darc, table + 8)[0]
    found = {}
    for i in range(count):
        name, start, size = struct.unpack_from("<III", darc, table + 12 * i)
        if not name >> 24:
            text = darc[table + 12 * count + name:table + length].decode("utf-16le", "ignore")
            found[text.split("\0")[0]] = (start, size)
    return found


def is_right(key):
    """Whether the logo of makerom is signed with it."""
    if hashlib.sha256(key).hexdigest() != KEY_HASH:
        return False
    old = unpack(BASE.read_bytes())
    return len(key) == 32 and hmac.digest(key, old[:-SIGNATURE_SIZE], "sha256") == old[-SIGNATURE_SIZE:]


def build(path):
    path = Path(path)
    path.unlink(missing_ok=True)
    if not KEY.exists():
        print("No meta/logo.key, so the CIA gets the logo of makerom")
        return
    key = KEY.read_bytes()
    if not is_right(key):
        raise SystemExit("meta/logo.key is not the key of the HOME Menu")
    packed = pack(sign(draw_archive(), key))
    data = unpack(packed)
    if len(packed) > MAX_SIZE or sign(data[:-SIGNATURE_SIZE], key) != data or data != sign(draw_archive(), key):
        raise SystemExit(f"The start logo has {len(packed)} bytes, more than {MAX_SIZE}, or its signature is wrong")
    path.write_bytes(packed + bytes(MAX_SIZE - len(packed)))
    print(f"Generated {path} ({len(packed)} of {MAX_SIZE} bytes, signed)")


def sign(archive, key):
    return archive + hmac.digest(key, archive, "sha256")


def draw_archive():
    old = unpack(BASE.read_bytes())
    darc, files = bytearray(old), files_of(old)
    for name, image in (("logo", draw_logo()), ("bubbles", draw_cards()), ("waves", draw_waves())):
        start, size = files[f"{name}.bclim"]
        data = encode(image)
        assert len(data) == size - 0x28 and darc[start + len(data):][:4] == b"CLIM"
        darc[start:start + len(data)] = data
        struct.pack_into("<HH", darc, start + size - 12, *image.size)

    # The colours of the logo come from its picture instead of being white, and it is shown pixel by pixel.
    start, size = files["NintendoLogo_U_00.bclyt"]
    layout = bytes(darc[start:start + size])
    combiner, plain = bytes.fromhex("4404000040240000"), bytes.fromhex("4004000040240000")
    assert layout.count(combiner) == 1
    layout = layout.replace(combiner, plain)
    pane = [m.start() - 12 for m in re.finditer(rb"logo_00\0", layout) if layout[m.start() - 12:m.start() - 8] == b"pic1"]
    assert len(pane) == 1 and struct.unpack_from("<2f", layout, pane[0] + 68) == (256.0, 46.0)
    layout = bytearray(layout)
    struct.pack_into("<4f", layout, pane[0] + 60, LOGO_SCALE, LOGO_SCALE, *map(float, LOGO_SIZE))
    darc[start:start + size] = layout

    archive = bytes(darc[:-SIGNATURE_SIZE])
    assert struct.unpack_from("<I", archive, 12)[0] == len(archive) == len(old) - SIGNATURE_SIZE
    return archive


if __name__ == "__main__":
    build(sys.argv[1] if len(sys.argv) > 1 else ROOT / "meta" / "logo.lz")
