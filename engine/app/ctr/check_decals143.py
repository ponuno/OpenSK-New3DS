"""Verify that the snow and rope passes run during both camera sweeps."""
from pathlib import Path
import re
import sys

from PIL import Image, ImageChops, ImageStat


def check(root):
    log = (root / "run.log").read_text(errors="replace")
    sheet = Image.new("RGB", (1200, 480))
    for view, material in enumerate(("snow", "rope")):
        counts = []
        samples = []
        for col, frame in enumerate((60, 80, 100)):
            data = (root / f"decal143-{view}-{frame}.bgr").read_bytes()
            if len(data) not in (400*720, 800*720):
                raise ValueError(f"{view}/{frame}: invalid frame size")
            image = Image.frombytes("RGB", (len(data)//720, 240), data, "raw", "BGR").resize((400, 240))
            samples.append(image.crop((30, 35, 370, 215)))
            sheet.paste(image, (400*col, 240*view))
            row = re.search(rf"CTR143 view {view} frame {frame} snow (\d+) rope (\d+)", log)
            counts.append(int(row[view+1]))
        print(material, counts)
        if view:
            sheet.save(root / "decals143.png")
        if not counts[0] < counts[1] < counts[2]:
            raise ValueError(f"{material}: no submissions during camera turn")
        for a,b in zip(samples,samples[1:]):
            if max(ImageStat.Stat(ImageChops.difference(a,b)).mean) < 1:
                raise ValueError(f"{material}: camera did not move")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
