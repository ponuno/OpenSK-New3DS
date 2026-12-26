import os
import re
from pathlib import Path
from PIL import Image, ImageChops, ImageStat

sd = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
log = (sd / "OpenSK64.txt").read_text(encoding="utf-8", errors="replace")
assert re.search(r'CTR64 batch reuse [1-9]', log)
assert re.search(r'CTR64 index hits [1-9]', log)
assert "CTR64 simulation" in log
for stage in ("move", "talk", "enter", "exit", "end"):
    assert f"CTR64 play {stage}" in log, stage
assert re.search(r"CTR64 play end .* empty 0 IO errors 0\b", log)
for region, x, y in [(6, -2900, -43355), (7, 16683, -17984)]:
    match = re.search(fr"CTR64 region {region} x (\S+) y (\S+) .* resident (\d+) KiB", log)
    assert match and abs(float(match[1])-x)<250 and abs(float(match[2])-y)<250
    assert int(match[3])<=6444
    print(match[0])
for name in ("walk", "lucan", "return", "stable", "remote"):
    raw = (sd / f"{name}64.bgr").read_bytes()
    assert len(raw)==288000
    image = Image.frombytes("RGB", (400,240), raw, "raw", "BGR")
    image.save(f"build/ctr-shared/{name}64.png")
    assert len(image.getcolors(96300))>300, name
    previous = Image.open(f"build/ctr-shared/{name}63.png").convert("RGB")
    mae = ImageStat.Stat(ImageChops.difference(image, previous)).mean
    print(f"{name}64 vs build/ctr-shared/{name}63.png RGB MAE R {mae[0]:.2f} G {mae[1]:.2f} B {mae[2]:.2f} RGB {sum(mae)/3:.2f}")
print("CTR64 route and two remote regions OK")
