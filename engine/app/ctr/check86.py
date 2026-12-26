import os
import sys
import re
from pathlib import Path
from PIL import Image, ImageChops, ImageStat
from analyze77 import load

sd = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
if len(sys.argv)>1:
    start=(int(sys.argv[1])-621355968000000000)*100
    for i in range(1,5):
        for path in (sd/f"upper86-{i}.bgr",sd/f"menu86-{i}.raw"):
            assert path.stat().st_mtime_ns>=start,path
log = (sd / "OpenSK86.txt").read_text(encoding="utf-8", errors="replace")
assert re.search(r'CTR86 batch reuse [1-9]', log)
assert re.search(r'CTR86 index hits [1-9]', log)
assert "CTR86 simulation" in log
for stage in ("move", "talk", "enter", "exit", "end"):
    assert f"CTR86 play {stage}" in log, stage
assert re.search(r"CTR86 play end .* empty 0 IO errors 0\b", log)
assert re.search(r"CTR86 scaled [1-9]", log)
visibility = re.search(r"CTR86 visibility candidates (\d+) budget (\d+) lost (\d+) alpha (\d+) kept (\d+)", log)
assert visibility, "CTR86 visibility line missing"
candidates, budget, lost, alpha, kept = (int(visibility[i]) for i in range(1, 6))
assert candidates > 0 and kept > 0, (candidates, kept)
print(f"CTR86 visibility candidates {candidates} budget {budget} lost {lost} alpha {alpha} kept {kept}")
lod = re.search(r"CTR86 lod fallback (\d+) matched (\d+) to3d (\d+) to2d (\d+)", log)
assert lod, "CTR86 lod line missing"
fallback, matched, to3d, to2d = (int(lod[i]) for i in range(1, 5))
assert fallback > 0 and matched > 0, (fallback, matched)
print(f"CTR86 lod fallback {fallback} matched {matched} to3d {to3d} to2d {to2d}")
rows = load(sd / "OpenSK86.csv")
trace = re.search(r"CTR86 trace rows (\d+) ticks (\d+)", log)
assert trace and len(rows)==int(trace[1]) and rows[-1]["frame"]==int(trace[2])
assert sum(r["mode"]==1 for r in rows)==int(re.search(r"CTR86 scaled (\d+)", log)[1])
assert any(r["reads"] and r["bytes"] for r in rows)
assert any(r["gpu_wait"] and r["models"] for r in rows)
assert any(r["requested"] and r["pace"] for r in rows)
packets = re.search(r"CTR86 packets hits (\d+) misses (\d+) avoided (\d+) occluded (\d+)", log)
assert packets, "CTR86 packets line missing"
hits, misses, avoided, occluded = (int(packets[i]) for i in range(1, 5))
assert hits > 0 and avoided > 0, (hits, avoided)
print(f"CTR86 packets hits {hits} misses {misses} avoided {avoided} occluded {occluded}")
for region, x, y in [(6, -2900, -43355), (7, 16683, -17986)]:
    match = re.search(fr"CTR86 region {region} x (\S+) y (\S+) .* resident (\d+) KiB", log)
    assert match and abs(float(match[1])-x)<250 and abs(float(match[2])-y)<250
    assert int(match[3])<=6144
    print(match[0])
for name in ("walk", "lucan", "return", "stable", "remote"):
    raw = (sd / f"{name}86.bgr").read_bytes()
    assert len(raw)==400*240*3
    image = Image.frombytes("RGB", (400,240), raw, "raw", "BGR")
    image.save(f"build/ctr-shared/{name}86.png")
    assert len(image.getcolors(400*240))>300, name
    previous = Image.open(f"build/ctr-shared/{name}85.png").convert("RGB")
    mae = ImageStat.Stat(ImageChops.difference(image, previous)).mean
    assert sum(mae)/3 < 15, (name, mae)
    print(f"{name}86 vs build/ctr-shared/{name}85.png RGB MAE R {mae[0]:.2f} G {mae[1]:.2f} B {mae[2]:.2f} RGB {sum(mae)/3:.2f}")
print("CTR86 route and two remote regions OK")
upper=Image.new("RGB",(800,480))
assert len(re.findall(r"CTR86 preview 3 \w+ triangles [1-9]\d* textured [1-9]",log))>=2
armor=Image.frombytes("RGB",(400,240),(sd/"armor86.bgr").read_bytes(),"raw","BGR")
armor.save("build/ctr-shared/armor86.png")
for tab in (2,3):
    names=re.findall(rf"CTR86 card {tab} step \d+ (.+)",log)
    assert len(names)==3 and names[0]==names[2]!=names[1],names
for i,menu in enumerate(("statsmenu","magicmenu","inventorymenu","map")):
    record=re.search(rf"CTR86 menu {i+1} movie (\d+) vertices (\d+)",log)
    assert record and record[1]=="1" and int(record[2])>6,menu
    assert re.search(rf"menu: {menu} closed: .*?, 0 script errors",log),menu
    print(menu,"movie")
    image=Image.frombytes("RGB",(400,240),(sd/f"upper86-{i+1}.bgr").read_bytes(),"raw","BGR")
    if menu=="inventorymenu":
        blade=Image.frombytes("RGB",(400,240),(sd/"blade86.bgr").read_bytes(),"raw","BGR")
        blade.save("build/ctr-shared/blade86.png")
        delta=ImageChops.difference(blade,image).crop((0,0,180,240))
        assert sum(ImageStat.Stat(delta).mean)>1,"blade did not turn"
    assert len(image.getcolors(400*240))>10,menu
    upper.paste(image,(i%2*400,i//2*240))
upper.save("build/ctr-shared/upper86.png")
import struct
sheet = Image.new("RGB",(960,720))
for i,name in enumerate(["home83","menu86-1","menu86-2","menu86-3","menu86-4","menu86-5","talk83"]):
    pixels=struct.unpack("<76800H",(sd / (name+".raw")).read_bytes())
    assert len(set(pixels))>10, name
    panel=Image.new("RGB",(240,320))
    panel.putdata([((p>>11)*255//31,((p>>5)&63)*255//63,(p&31)*255//31) for p in pixels])
    sheet.paste(panel.transpose(Image.Transpose.ROTATE_90),(320*(i%3),240*(i//3)))
sheet.save("build/ctr-shared/panels86.png")
