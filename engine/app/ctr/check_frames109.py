"""Compare the seven captures of each frozen snapshot from -World95 Gpu109."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image
from check_gpu107 import TRIALS


def compare(root):
    for scene in ("cart", "crowd"):
        frames = {}
        for key in TRIALS:
            path = root / f"test109-{scene}-{key}.bgr"
            data = path.read_bytes()
            if len(data) != 800*240*3:
                raise ValueError(f"{path}: invalid Wide capture")
            image = Image.frombytes("RGB", (800, 240), data, "raw", "BGR")
            image.resize((400, 240), Image.Resampling.LANCZOS).save(path.with_suffix(".png"))
            frames[key] = np.asarray(image, dtype=np.int16)[20:]
            delta = np.abs(frames[key] - frames["full"])
            print(f"{scene}/{key}: mean {delta.mean():.6f}, max {delta.max()}, pixels >=16: "
                  f"{np.count_nonzero(delta.max(axis=2) >= 16)}/{delta.shape[0]*delta.shape[1]}")
        if not np.array_equal(frames["full"], frames["repeat"]):
            raise ValueError(f"{scene}: baseline drift")
        if not np.array_equal(frames["full"], frames["core2"]):
            raise ValueError(f"{scene}: parallel skinning changed a stable frame")


if __name__ == "__main__":
    compare(Path(sys.argv[1]))
