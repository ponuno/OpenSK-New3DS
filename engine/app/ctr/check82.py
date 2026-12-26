import os
import re
from pathlib import Path
from PIL import Image, ImageChops, ImageStat
from analyze77 import load

sd = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
log = (sd / "OpenSK82.txt").read_text(encoding="utf-8", errors="replace")
assert re.search(r'CTR82 batch reuse [1-9]', log)
assert re.search(r'CTR82 index hits [1-9]', log)
assert "CTR82 simulation" in log
for stage in ("move", "talk", "enter", "exit", "end"):
    assert f"CTR82 play {stage}" in log, stage
assert re.search(r"CTR82 play end .* empty 0 IO errors 0\b", log)
assert re.search(r"CTR82 scaled [1-9]", log)
visibility = re.search(r"CTR82 visibility candidates (\d+) budget (\d+) lost (\d+) alpha (\d+) kept (\d+)", log)
assert visibility, "CTR82 visibility line missing"
candidates, budget, lost, alpha, kept = (int(visibility[i]) for i in range(1, 6))
assert candidates > 0 and kept > 0, (candidates, kept)
print(f"CTR82 visibility candidates {candidates} budget {budget} lost {lost} alpha {alpha} kept {kept}")
lod = re.search(r"CTR82 lod fallback (\d+) matched (\d+) to3d (\d+) to2d (\d+)", log)
assert lod, "CTR82 lod line missing"
fallback, matched, to3d, to2d = (int(lod[i]) for i in range(1, 5))
assert fallback > 0 and matched > 0, (fallback, matched)
print(f"CTR82 lod fallback {fallback} matched {matched} to3d {to3d} to2d {to2d}")
rows = load(sd / "OpenSK82.csv")
trace = re.search(r"CTR82 trace rows (\d+) ticks (\d+)", log)
assert trace and len(rows)==int(trace[1]) and rows[-1]["frame"]==int(trace[2])
assert sum(r["mode"]==1 for r in rows)==int(re.search(r"CTR82 scaled (\d+)", log)[1])
assert any(r["reads"] and r["bytes"] for r in rows)
assert any(r["gpu_wait"] and r["models"] for r in rows)
assert any(r["requested"] and r["pace"] for r in rows)
packets = re.search(r"CTR82 packets hits (\d+) misses (\d+) avoided (\d+) occluded (\d+)", log)
assert packets, "CTR82 packets line missing"
hits, misses, avoided, occluded = (int(packets[i]) for i in range(1, 5))
assert hits > 0 and avoided > 0, (hits, avoided)
print(f"CTR82 packets hits {hits} misses {misses} avoided {avoided} occluded {occluded}")
for region, x, y in [(6, -2900, -43355), (7, 16683, -17984)]:
    match = re.search(fr"CTR82 region {region} x (\S+) y (\S+) .* resident (\d+) KiB", log)
    assert match and abs(float(match[1])-x)<250 and abs(float(match[2])-y)<250
    assert int(match[3])<=6144
    print(match[0])
for name in ("walk", "lucan", "return", "stable", "remote"):
    raw = (sd / f"{name}82.bgr").read_bytes()
    assert len(raw)==400*240*3
    image = Image.frombytes("RGB", (400,240), raw, "raw", "BGR")
    image.save(f"build/ctr-shared/{name}82.png")
    assert len(image.getcolors(400*240))>300, name
    previous = Image.open(f"build/ctr-shared/{name}81.png").convert("RGB")
    mae = ImageStat.Stat(ImageChops.difference(image, previous)).mean
    assert sum(mae)/3 < 15, (name, mae)
    print(f"{name}82 vs build/ctr-shared/{name}81.png RGB MAE R {mae[0]:.2f} G {mae[1]:.2f} B {mae[2]:.2f} RGB {sum(mae)/3:.2f}")
print("CTR82 route and two remote regions OK")
