import os
import re
from pathlib import Path
from PIL import Image, ImageChops, ImageStat

sd = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
log = (sd / "OpenSK70.txt").read_text(encoding="utf-8", errors="replace")
assert re.search(r'CTR70 batch reuse [1-9]', log)
assert re.search(r'CTR70 index hits [1-9]', log)
assert "CTR70 simulation" in log
for stage in ("move", "talk", "enter", "exit", "end"):
    assert f"CTR70 play {stage}" in log, stage
assert re.search(r"CTR70 play end .* empty 0 IO errors 0\b", log)
for region, x, y in [(6, -2900, -43355), (7, 16683, -17984)]:
    match = re.search(fr"CTR70 region {region} x (\S+) y (\S+) .* resident (\d+) KiB", log)
    assert match and abs(float(match[1])-x)<250 and abs(float(match[2])-y)<250
    assert int(match[3])<=6144
    print(match[0])
for name in ("walk", "lucan", "return", "stable", "remote"):
    raw = (sd / f"{name}70.bgr").read_bytes()
    assert len(raw)==288000
    image = Image.frombytes("RGB", (400,240), raw, "raw", "BGR")
    image.save(f"build/ctr-shared/{name}70.png")
    assert len(image.getcolors(400*240))>300, name
    previous = Image.open(f"build/ctr-shared/{name}69.png").convert("RGB")
    mae = ImageStat.Stat(ImageChops.difference(image, previous)).mean
    print(f"{name}70 vs build/ctr-shared/{name}69.png RGB MAE R {mae[0]:.2f} G {mae[1]:.2f} B {mae[2]:.2f} RGB {sum(mae)/3:.2f}")
print("CTR70 route and two remote regions OK")
