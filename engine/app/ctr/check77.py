import os
import re
from pathlib import Path
from PIL import Image, ImageChops, ImageStat
from analyze77 import load

sd = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
log = (sd / "OpenSK77.txt").read_text(encoding="utf-8", errors="replace")
assert re.search(r'CTR77 batch reuse [1-9]', log)
assert re.search(r'CTR77 index hits [1-9]', log)
assert "CTR77 simulation" in log
for stage in ("move", "talk", "enter", "exit", "end"):
    assert f"CTR77 play {stage}" in log, stage
assert re.search(r"CTR77 play end .* empty 0 IO errors 0\b", log)
assert re.search(r"CTR77 scaled [1-9]", log)
rows = load(sd / "OpenSK77.csv")
trace = re.search(r"CTR77 trace rows (\d+) ticks (\d+)", log)
assert trace and len(rows)==int(trace[1]) and rows[-1]["frame"]==int(trace[2])
assert sum(r["mode"]==1 for r in rows)==int(re.search(r"CTR77 scaled (\d+)", log)[1])
assert any(r["reads"] and r["bytes"] for r in rows)
assert any(r["gpu_wait"] and r["models"] for r in rows)
assert any(r["requested"] and r["pace"] for r in rows)
packets = re.search(r"CTR77 packets hits (\d+) misses (\d+) avoided (\d+) occluded (\d+)", log)
assert packets, "CTR77 packets line missing"
hits, misses, avoided, occluded = (int(packets[i]) for i in range(1, 5))
assert hits > 0 and avoided > 0, (hits, avoided)
print(f"CTR77 packets hits {hits} misses {misses} avoided {avoided} occluded {occluded}")
for region, x, y in [(6, -2900, -43355), (7, 16683, -17984)]:
    match = re.search(fr"CTR77 region {region} x (\S+) y (\S+) .* resident (\d+) KiB", log)
    assert match and abs(float(match[1])-x)<250 and abs(float(match[2])-y)<250
    assert int(match[3])<=6144
    print(match[0])
for name in ("walk", "lucan", "return", "stable", "remote"):
    raw = (sd / f"{name}77.bgr").read_bytes()
    assert len(raw)==288000
    image = Image.frombytes("RGB", (400,240), raw, "raw", "BGR")
    image.save(f"build/ctr-shared/{name}77.png")
    assert len(image.getcolors(400*240))>300, name
    previous = Image.open(f"build/ctr-shared/{name}76.png").convert("RGB")
    mae = ImageStat.Stat(ImageChops.difference(image, previous)).mean
    assert sum(mae)/3 < 15, (name, mae)
    print(f"{name}77 vs build/ctr-shared/{name}76.png RGB MAE R {mae[0]:.2f} G {mae[1]:.2f} B {mae[2]:.2f} RGB {sum(mae)/3:.2f}")
print("CTR77 route and two remote regions OK")
