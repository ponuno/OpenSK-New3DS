"""Extract the small optional CTR overlay from the player's own OSKU v1."""
import argparse
import struct
from pathlib import Path

from PIL import Image


def extract(src):
    data = src.read_bytes()
    magic, version, images, count, _, _, io, so = struct.unpack_from("<4s4H3I", data)
    if magic != b"OSKU" or version != 1 or not images:
        raise ValueError("expected hud.osk v1 (osk-hud bake)")
    width, height, fmt, offset, size = struct.unpack_from("<HHB3xII", data, io)
    if fmt or size != width * height * 4 or offset + size > len(data):
        raise ValueError("invalid RGBA atlas")
    atlas = Image.frombytes("RGBA", (width, height), data[offset:offset + size])
    sprites = {}
    for i in range(count):
        name, page, x, y, w, h = struct.unpack_from("<32sH2x4H", data, so + i * 76)
        if not page and w and h and x + w <= width and y + h <= height:
            sprites[name.rstrip(b"\0").decode()] = atlas.crop((x, y, x + w, y + h))
    out = bytearray(b"H951")

    def add(name, w, h, eye=False):
        im = sprites[name]
        if eye:
            padded = Image.new("RGBA", (48, 22))
            padded.paste(im, ((48 - im.width) // 2, (22 - im.height) // 2))
            im = padded
        rgba = im.resize((w, h), Image.Resampling.LANCZOS).tobytes()
        for r, g, b, a in struct.iter_unpack("4B", rgba):
            out.extend(struct.pack("<H", (r >> 4) << 12 | (g >> 4) << 8 | (b >> 4) << 4 | (a >> 4)))

    add("compass_frame", 200, 18)
    add("enemy_empty", 160, 10)
    add("enemy_full", 160, 10)
    for i in range(9):
        add(f"sneak_{i}", 44, 20, True)
    for kind in ("quest", "questdoor", "playerset"):
        add("marker_" + kind, 10, 16)
    return out


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("hud", type=Path)
    ap.add_argument("output", type=Path)
    args = ap.parse_args()
    args.output.write_bytes(extract(args.hud))
