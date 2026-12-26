import os
import re
from pathlib import Path
from PIL import Image, ImageChops, ImageStat
from analyze77 import load

sd = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
log = (sd / "OpenSK85.txt").read_text(encoding="utf-8", errors="replace")
assert re.search(r'CTR85 batch reuse [1-9]', log)
assert re.search(r'CTR85 index hits [1-9]', log)
assert "CTR85 simulation" in log
for stage in ("move", "talk", "enter", "exit", "end"):
    assert f"CTR85 play {stage}" in log, stage
assert re.search(r"CTR85 play end .* empty 0 IO errors 0\b", log)
assert re.search(r"CTR85 scaled [1-9]", log)
visibility = re.search(r"CTR85 visibility candidates (\d+) budget (\d+) lost (\d+) alpha (\d+) kept (\d+)", log)
assert visibility, "CTR85 visibility line missing"
candidates, budget, lost, alpha, kept = (int(visibility[i]) for i in range(1, 6))
assert candidates > 0 and kept > 0, (candidates, kept)
print(f"CTR85 visibility candidates {candidates} budget {budget} lost {lost} alpha {alpha} kept {kept}")
lod = re.search(r"CTR85 lod fallback (\d+) matched (\d+) to3d (\d+) to2d (\d+)", log)
assert lod, "CTR85 lod line missing"
fallback, matched, to3d, to2d = (int(lod[i]) for i in range(1, 5))
assert fallback > 0 and matched > 0, (fallback, matched)
print(f"CTR85 lod fallback {fallback} matched {matched} to3d {to3d} to2d {to2d}")
rows = load(sd / "OpenSK85.csv")
trace = re.search(r"CTR85 trace rows (\d+) ticks (\d+)", log)
assert trace and len(rows)==int(trace[1]) and rows[-1]["frame"]==int(trace[2])
assert sum(r["mode"]==1 for r in rows)==int(re.search(r"CTR85 scaled (\d+)", log)[1])
assert any(r["reads"] and r["bytes"] for r in rows)
assert any(r["gpu_wait"] and r["models"] for r in rows)
assert any(r["requested"] and r["pace"] for r in rows)
packets = re.search(r"CTR85 packets hits (\d+) misses (\d+) avoided (\d+) occluded (\d+)", log)
assert packets, "CTR85 packets line missing"
hits, misses, avoided, occluded = (int(packets[i]) for i in range(1, 5))
assert hits > 0 and avoided > 0, (hits, avoided)
print(f"CTR85 packets hits {hits} misses {misses} avoided {avoided} occluded {occluded}")
for region, x, y in [(6, -2900, -43355), (7, 16683, -17985)]:
    match = re.search(fr"CTR85 region {region} x (\S+) y (\S+) .* resident (\d+) KiB", log)
    assert match and abs(float(match[1])-x)<250 and abs(float(match[2])-y)<250
    assert int(match[3])<=6144
    print(match[0])
for name in ("walk", "lucan", "return", "stable", "remote"):
    raw = (sd / f"{name}85.bgr").read_bytes()
    assert len(raw)==400*240*3
    image = Image.frombytes("RGB", (400,240), raw, "raw", "BGR")
    image.save(f"build/ctr-shared/{name}85.png")
    assert len(image.getcolors(400*240))>300, name
    previous = Image.open(f"build/ctr-shared/{name}84.png").convert("RGB")
    mae = ImageStat.Stat(ImageChops.difference(image, previous)).mean
    assert sum(mae)/3 < 15, (name, mae)
    print(f"{name}85 vs build/ctr-shared/{name}84.png RGB MAE R {mae[0]:.2f} G {mae[1]:.2f} B {mae[2]:.2f} RGB {sum(mae)/3:.2f}")
print("CTR85 route and two remote regions OK")
upper=Image.new("RGB",(800,480))
for i,menu in enumerate(("statsmenu","magicmenu","inventorymenu","map")):
    record=re.search(rf"CTR85 menu {i+1} movie (\d+) vertices (\d+)",log)
    assert record and int(record[2])>0,menu
    if any((sd/"3ds/OpenSK58"/(menu+ext)).exists() for ext in (".oswf",".oswz")):
        assert record[1]=="1" and int(record[2])>6,menu
    print(menu, "movie" if record[1]=="1" else "fallback")
    image=Image.frombytes("RGB",(400,240),(sd/f"upper85-{i+1}.bgr").read_bytes(),"raw","BGR")
    assert len(image.getcolors(400*240))>10,menu
    upper.paste(image,(i%2*400,i//2*240))
upper.save("build/ctr-shared/upper85.png")
import struct
sheet = Image.new("RGB",(960,720))
for i,name in enumerate(["home83","menu83-1","menu83-2","menu83-3","menu83-4","menu83-5","talk83"]):
    pixels=struct.unpack("<76800H",(sd / (name+".raw")).read_bytes())
    assert len(set(pixels))>10, name
    panel=Image.new("RGB",(240,320))
    panel.putdata([((p>>11)*255//31,((p>>5)&63)*255//63,(p&31)*255//31) for p in pixels])
    sheet.paste(panel.transpose(Image.Transpose.ROTATE_90),(320*(i%3),240*(i//3)))
sheet.save("build/ctr-shared/panels85.png")
