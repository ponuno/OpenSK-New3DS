import os
import re
from pathlib import Path
from PIL import Image

sd = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
log = (sd / "OpenSK58.txt").read_text(encoding="utf-8", errors="replace")
for stage in ("move", "talk", "enter", "exit", "end"):
    assert f"CTR58 play {stage}" in log, stage
assert re.search(r"CTR58 play end .* empty 0 IO errors 0\b", log)
for region, x, y in [(6, -2900, -43355), (7, 16683, -17984)]:
    match = re.search(fr"CTR58 region {region} x (\S+) y (\S+) .* resident (\d+) KiB", log)
    assert match and abs(float(match[1])-x)<250 and abs(float(match[2])-y)<250
    assert int(match[3])<=6144
    print(match[0])
for name in ("walk", "lucan", "return", "remote", "stable"):
    raw = (sd / f"{name}58.bgr").read_bytes()
    assert len(raw)==288000
    image = Image.frombytes("RGB", (400,240), raw, "raw", "BGR")
    image.save(f"build/ctr-shared/{name}58.png")
    assert len(image.getcolors(96000))>300, name
print("CTR58 route and two remote regions OK")
