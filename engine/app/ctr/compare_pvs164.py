"""Compare repeated Solitude captures with city visibility disabled/enabled."""
from pathlib import Path
from statistics import mean
import re
import sys

from PIL import Image, ImageChops, ImageStat
from compare161 import compare


def frames(root):
    log = (root / "run.log").read_text(errors="replace")
    if "visibility table damaged" in log or "visibility table is older" in log:
        raise ValueError(f"{root}: incompatible PVS")
    rows = re.findall(r"CTR164 PVS views (\d+) covered (\d+) tested (\d+) hidden (\d+) groups (\d+) skipped (\d+)", log)
    if root.parent.name.startswith("on"):
        views, covered, tested, hidden, groups, skipped = map(int, rows[-1])
        assert 0 < covered <= views and 0 < hidden <= tested and skipped <= groups
        print(root.parent.name, f"coverage {covered/views:.1%}, refs hidden {hidden/tested:.1%}, batches {skipped}/{groups}")
    elif rows or "world: visibility table:" in log:
        raise ValueError(f"{root}: PVS enabled in control")
    return [Image.frombytes("RGB", (400, 240), (root/f"solitude96-{i}.bgr").read_bytes(),
                            "raw", "BGR") for i in range(3)]


def report(root, route):
    sheet = Image.new("RGB", (1200, 960))
    runs = {}
    for row, name in enumerate(("off", "on", "on2", "off2")):
        runs[name] = frames(root/name/route)
        for i, image in enumerate(runs[name]):
            sheet.paste(image, (400*i, 240*row))
    sheet.save(root/"comparison164.png")
    for suffix in ("", "2"):
        compare(root/("off"+suffix), route, "", root/("on"+suffix))
    for a, b in (("off", "off2"), ("on", "on2"), ("off", "on"), ("off2", "on2")):
        diff = [ImageChops.difference(x, y).crop((0, 20, 400, 240)) for x, y in zip(runs[a], runs[b])]
        print(a, b, "mean absolute pixel error (0–255):",
              *(round(mean(ImageStat.Stat(d).mean), 2) for d in diff))


if __name__ == "__main__":
    report(Path(sys.argv[1]), sys.argv[2])
