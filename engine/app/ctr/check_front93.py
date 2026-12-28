"""Check the OpenSK CTR Test 93 frontend self-test (mode F).

Run after Azahar has exited. The script reads the mode-F log and raw
framebuffer captures from Azahar's virtual SD, verifies the touch-driven
menu flow and isolated settings persistence, and converts every captured page
(top BGR 400x240 and bottom RGB565 320x240) to PNG under build/ctr-shared.

Optional argument: the run start time in .NET UTC ticks, same convention as
check92.py, to reject stale files.
"""
import os
import re
import struct
import sys
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / "build/ctr-shared"
SD = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
LOG = SD / "OpenSK93.txt"
TEST_CFG = SD / "3ds/OpenSK/settings93_test.cfg"
PAGES = ("main", "settings", "controls", "quit")
TOP_W, TOP_H = 400, 240
BOT_W, BOT_H = 320, 240
TOP_BYTES = TOP_W * TOP_H * 3
BOT_BYTES = BOT_W * BOT_H * 2


def capture_paths(page):
    return SD / f"front93_{page}.bgr", SD / f"front93_{page}.raw"


def check_fresh(start_ns):
    paths = [LOG, TEST_CFG]
    for page in PAGES:
        paths.extend(capture_paths(page))
    for path in paths:
        assert path.is_file(), f"missing {path}"
        assert path.stat().st_mtime_ns >= start_ns, f"stale {path}"


def decode_top(raw):
    assert len(raw) == TOP_BYTES, (len(raw), TOP_BYTES)
    return Image.frombytes("RGB", (TOP_W, TOP_H), raw, "raw", "BGR")


def decode_bottom(raw):
    assert len(raw) == BOT_BYTES, (len(raw), BOT_BYTES)
    pixels = struct.unpack("<76800H", raw)
    panel = Image.new("RGB", (240, 320))
    panel.putdata([((p >> 11) * 255 // 31,
                    ((p >> 5) & 63) * 255 // 63,
                    (p & 31) * 255 // 31) for p in pixels])
    image = panel.transpose(Image.Transpose.ROTATE_90)
    assert image.size == (BOT_W, BOT_H), image.size
    return image


def parse_cfg(path):
    values = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        values[key.strip()] = value.strip()
    return values


def main():
    if len(sys.argv) > 1:
        check_fresh((int(sys.argv[1]) - 621355968000000000) * 100)

    assert LOG.is_file(), f"missing {LOG}"
    log = LOG.read_text(encoding="utf-8", errors="replace")
    assert "CTR93 frontend PASS" in log, "mode F did not log PASS"
    assert "CTR93 frontend FAIL" not in log, "mode F logged FAIL"
    assert "CTR93 F test PASS" in log
    assert "CTR93 Skyrim title assets 1" in log
    assert "CTR93 F test FAIL" not in log
    for needle in (
        "CTR93 F isolated config sdmc:/3ds/OpenSK/settings93_test.cfg",
        "CTR93 F page main",
        "CTR93 F wide default 0 hint 1",
        "CTR93 F page settings wide 0 music 5",
        "CTR93 F page controls",
        "CTR93 F persistence loaded 1 match 1 wide 0 music 5",
        "CTR93 F exit action 1 page 0",
        "CTR93 F existing config preserved 1",
    ):
        assert needle in log, f"log missing: {needle}"
    assert "CTR93 F test PASS" in log
    # Mode F must leave before simulate(): no world/engine startup lines.
    assert "CTR91" not in log, "game initialization ran during mode F"
    assert "Loading Riverwood" not in log

    cfg = parse_cfg(TEST_CFG)
    assert cfg.get("version") == "1", cfg
    assert cfg.get("wide") == "0", cfg
    assert cfg.get("invert") == "0", cfg
    assert cfg.get("difficulty") == "2", cfg
    assert cfg.get("master") == "10", cfg
    assert cfg.get("music") == "5", cfg
    assert cfg.get("effects") == "10", cfg
    assert cfg.get("voice") == "10", cfg
    assert cfg.get("look_pct") == "100" and cfg.get("fps") == "0",cfg
    assert cfg.get("subtitles") == "0",cfg
    assert cfg.get("fg") == "1",cfg

    OUT.mkdir(parents=True, exist_ok=True)
    tops, bots = {}, {}
    selection={"main":0,"settings":2,"controls":3,"quit":4}
    for page in PAGES:
        top_path, bot_path = capture_paths(page)
        top = decode_top(top_path.read_bytes())
        idx=selection[page]
        expected=Image.open(ROOT/f"build/ctr93/title93-{idx}.png")
        assert ImageChops.difference(top,expected).getbbox() is None,page
        bottom = decode_bottom(bot_path.read_bytes())
        if page in ("main","quit"):
            expected_bottom=Image.open(ROOT/f"build/ctr93/touch93-{idx}.png")
            delta=ImageChops.difference(bottom,expected_bottom)
            assert all(high<=7 for _,high in delta.getextrema()),page
        assert top.size == (TOP_W, TOP_H)
        assert bottom.size == (BOT_W, BOT_H)
        top_colors = len(top.getcolors(TOP_W * TOP_H))
        bottom_colors = len(bottom.getcolors(BOT_W * BOT_H))
        assert top_colors > 128, (page, top_colors)
        assert bottom_colors > 32, (page, bottom_colors)
        top.save(OUT / f"front93_{page}_top.png")
        bottom.save(OUT / f"front93_{page}_bottom.png")
        tops[page], bots[page] = top, bottom
        print(f"front93 {page}: top {top_colors} colors, bottom {bottom_colors} colors")

    for a, b in (("main", "settings"), ("main", "controls"), ("settings", "controls")):
        assert ImageChops.difference(tops[a], tops[b]).getbbox() is not None, (a, b, "top")
        assert ImageChops.difference(bots[a], bots[b]).getbbox() is not None, (a, b, "bottom")

    sheet = Image.new("RGB", (TOP_W + BOT_W, TOP_H * len(PAGES)), (8, 12, 18))
    for i, page in enumerate(PAGES):
        sheet.paste(tops[page], (0, i * TOP_H))
        sheet.paste(bots[page], (TOP_W, i * TOP_H))
    sheet.save(OUT / "front93_sheet.png")
    print("CTR93 frontend PASS: mode F captures and isolated persistence OK")


if __name__ == "__main__":
    main()
