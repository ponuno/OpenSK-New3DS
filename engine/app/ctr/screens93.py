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
    if sys.argv[1:2] == ["--lock"]:
        root = Path(sys.argv[2])
        with Image.open(root/"lock93.png") as center:
            for side in ("left", "right"):
                with Image.open(root/f"lock-{side}.png") as extreme:
                    diff = ImageChops.difference(center, extreme)
                    # The cylinder is idle. Only the pick should move.
                    plate = diff.crop((138, 150, 240, 185))
                    if max(ImageStat.Stat(plate).mean) > 1:
                        raise SystemExit(f"Lock plate moved at {side}")
                    box = diff.crop((0, 22, 400, 211)).getbbox()
                    if not box or box[0] < 2 or box[2] > 398 or box[1] < 2 or box[3] > 187:
                        raise SystemExit(f"Missing or clipped pick at {side}: {box}")
                    print(f"Lock {side}: stationary plate, pick delta {box}")
    elif sys.argv[1:2] == ["--maestro"]:
        # Ignore the FPS and compass strip. Actor motion and particle
        # seeds can differ, so report both mean error and changed area.
        root = Path(sys.argv[2])
        for n in (60, 160, 260, 360):
            name = f"walk96-{n}.png"
            with Image.open(root / f"WalkCPU-{name}") as a, Image.open(root / f"WalkMaestro-{name}") as b:
                delta = ImageChops.difference(a, b).crop((0, 20, 400, 240))
                mean = sum(ImageStat.Stat(delta).mean) / 3
                changed = sum(delta.convert("L").histogram()[16:])
                print(f"Walk {n}: mean error {mean:.3f}/255, pixels with delta >=16: {changed}/88000")
    elif sys.argv[1:2] == ["--bards"]:
        # Fixed noon camera: the paving has fine stone edges. When the street
        # is missing, smooth blue terrain fills this patch instead.
        with Image.open(sys.argv[2]) as image:
            gray = image.convert("L")
            delta = ImageChops.difference(gray, ImageChops.offset(gray, 2, 0))
            detail = ImageStat.Stat(delta.crop((110, 190, 290, 235))).mean[0]
            print(f"Bards street paving contrast: {detail:.2f}")
            if detail < 5:
                raise SystemExit("Check missing paving before accepting Solitude FPS")
    elif sys.argv[1:2] == ["--compare-start"]:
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
