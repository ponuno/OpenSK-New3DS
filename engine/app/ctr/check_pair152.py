"""Compare paired first-person outputs captured by the Solitude FG probe."""
from pathlib import Path
import re
import sys

from PIL import Image, ImageChops


def check(folder, log):
    line = re.search(r"CTR152 capture (\d+)\((\d+)\) hands (\d+)", log)
    if not line or not all(map(int, line.groups())):
        raise ValueError("No first-person capture with FPS measurements")
    if not re.search(r"CTR152 first person pairs [1-9]\d* skin [1-9]\d*", log):
        raise ValueError("No skinned foreground submissions")
    images = []
    for kind in ("real", "extra"):
        data = (folder / f"fg151-{kind}.bgr").read_bytes()
        width = len(data) // (3 * 240)
        if width not in (400, 800) or len(data) != width * 720:
            raise ValueError("Incomplete BGR capture")
        images.append(Image.frombytes("RGB", (width, 240), data, "raw", "BGR"))
    real, extra = images
    delta = ImageChops.difference(real, extra)
    scale = width // 400
    hud = (5 * scale, 24, 163 * scale, 38)
    if delta.crop(hud).getbbox() or max(hi for _, hi in real.crop(hud).getextrema()) < 160:
        raise ValueError("FPS readout missing or shifted")
    comparison = Image.new("RGB", (400, 720))
    for y, image in enumerate((real, extra, delta.point(lambda v: min(255, v * 5)))):
        comparison.paste(image.resize((400, 240)), (0, y * 240))
    comparison.save(folder / "hands152.png")
    print(line.group(), "scene difference bounds", delta.getbbox())


if __name__ == "__main__":
    check(Path(sys.argv[1]), Path(sys.argv[2]).read_text(errors="replace"))
