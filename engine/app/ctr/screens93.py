"""Convert CTR93 native captures into correctly oriented PNG previews."""
from pathlib import Path
import sys

from PIL import Image, ImageChops, ImageStat


def convert(path):
    data = path.read_bytes()
    if path.suffix == ".raw" and len(data) == 320 * 240 * 2:
        image = Image.frombytes("RGB", (240, 320), data, "raw", "BGR;16")
        image = image.transpose(Image.Transpose.ROTATE_90)
    elif path.suffix == ".bgr" and len(data) in (400 * 720, 800 * 720):
        image = Image.frombytes("RGB", (len(data) // 720, 240), data, "raw", "BGR")
        image = image.resize((400, 240), Image.Resampling.LANCZOS)
    else:
        raise ValueError(f"{path}: unexpected screen size ({len(data)} bytes)")
    output = path.with_suffix(".png") if path.suffix==".bgr" else path.with_name(path.stem+"-bottom.png")
    image.save(output)
    print(output, image.size)


if __name__ == "__main__":
    if sys.argv[1:2] == ["--compare-start"]:
        # Stationary Riverwood probe. Ignore the FPS, compass and bottom HUD.
        with Image.open(sys.argv[2]) as first, Image.open(sys.argv[3]) as later:
            box = (0, 60, 400, 210)
            delta = ImageChops.difference(first.crop(box), later.crop(box))
            error = sum(ImageStat.Stat(delta).mean) / 3
            print(f"Riverwood first vs settled: mean channel difference {error:.2f}/255")
            if error > 20:
                raise SystemExit("First frame differs materially from the settled scene")
    else:
        for arg in sys.argv[1:]:
            convert(Path(arg))
