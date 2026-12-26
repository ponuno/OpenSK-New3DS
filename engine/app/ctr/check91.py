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
        for path in (sd/f"upper91-{i}.bgr",sd/f"menu91-{i}.raw"):
            assert path.stat().st_mtime_ns>=start,path
log = (sd / "OpenSK91.txt").read_text(encoding="utf-8", errors="replace")
assert "app: audio ok, 5/5 packs" in log
assert "soundscape: 50 music types, 258 tracks" in log
assert "CTR audio OpenDSP" in log
assert "audio: cannot open" not in log and "menu: no sound" not in log
assert "audio: no memory" not in log and "CTR bulk alloc failed" not in log
close = re.search(r"CTR audio close writes (\d+) dropped (\d+)", log)
assert close and int(close[1]) > 1000 and int(close[2]) == 0, close
assert {"walk", "play", "end"} <= {re.search(r"CTR91 audio (\w+)", l)[1] for l in log.splitlines() if "CTR91 audio " in l}
for line in [l for l in log.splitlines() if "CTR91 audio " in l]:
    assert "underruns 0" in line and "errors 0" in line and "loads 0" in line, line
    assert "/4096 KiB" in line, line
assert re.search(r"CTR91 audio walk .* beds \d+ steps [1-9]\d* music \S+/\S+", log)
assert re.search(r"CTR91 audio play .* streams 1 .* music \S+/MUSExplore\w+", log)
assert re.search(r"dialogue: voice start sound/voice/.* -> queued", log)
assert re.search(r"dialogue: voice playing after \d+ ms", log)
print("CTR91 audio", close[0])
assert re.search(r'CTR91 batch reuse [1-9]', log)
assert re.search(r'CTR91 index hits [1-9]', log)
assert "CTR91 simulation" in log
for stage in ("move", "talk", "enter", "exit", "end"):
    assert f"CTR91 play {stage}" in log, stage
assert re.search(r"CTR91 play end .* empty 0 IO errors 0\b", log)
assert re.search(r"CTR91 scaled [1-9]", log)
visibility = re.search(r"CTR91 visibility candidates (\d+) budget (\d+) lost (\d+) alpha (\d+) kept (\d+)", log)
assert visibility, "CTR91 visibility line missing"
candidates, budget, lost, alpha, kept = (int(visibility[i]) for i in range(1, 6))
assert candidates > 0 and kept > 0, (candidates, kept)
print(f"CTR91 visibility candidates {candidates} budget {budget} lost {lost} alpha {alpha} kept {kept}")
lod = re.search(r"CTR91 lod fallback (\d+) matched (\d+) to3d (\d+) to2d (\d+)", log)
assert lod, "CTR91 lod line missing"
fallback, matched, to3d, to2d = (int(lod[i]) for i in range(1, 5))
assert fallback > 0 and matched > 0, (fallback, matched)
print(f"CTR91 lod fallback {fallback} matched {matched} to3d {to3d} to2d {to2d}")
rows = load(sd / "OpenSK91.csv")
trace = re.search(r"CTR91 trace rows (\d+) ticks (\d+)", log)
assert trace and len(rows)==int(trace[1]) and rows[-1]["frame"]==int(trace[2])
assert sum(r["mode"]==1 for r in rows)==int(re.search(r"CTR91 scaled (\d+)", log)[1])
assert any(r["reads"] and r["bytes"] for r in rows)
assert any(r["gpu_wait"] and r["models"] for r in rows)
assert any(r["requested"] and r["pace"] for r in rows)
packets = re.search(r"CTR91 packets hits (\d+) misses (\d+) avoided (\d+) occluded (\d+)", log)
assert packets, "CTR91 packets line missing"
hits, misses, avoided, occluded = (int(packets[i]) for i in range(1, 5))
assert hits > 0 and avoided > 0, (hits, avoided)
print(f"CTR91 packets hits {hits} misses {misses} avoided {avoided} occluded {occluded}")
for region, x, y in [(6, -2910, -43355), (7, 16683, -17991)]:
    match = re.search(fr"CTR91 region {region} x (\S+) y (\S+) .* resident (\d+) KiB", log)
    assert match and abs(float(match[1])-x)<250 and abs(float(match[2])-y)<250
    assert int(match[3])<=6144
    print(match[0])
for name in ("walk", "lucan", "return", "stable", "remote"):
    raw = (sd / f"{name}91.bgr").read_bytes()
    assert len(raw)==400*240*3
    image = Image.frombytes("RGB", (400,240), raw, "raw", "BGR")
    image.save(f"build/ctr-shared/{name}91.png")
    assert len(image.getcolors(400*240))>300, name
    previous = Image.open(f"build/ctr-shared/{name}90.png").convert("RGB")
    mae = ImageStat.Stat(ImageChops.difference(image, previous)).mean
    assert sum(mae)/3 < 15, (name, mae)
    print(f"{name}91 vs build/ctr-shared/{name}90.png RGB MAE R {mae[0]:.2f} G {mae[1]:.2f} B {mae[2]:.2f} RGB {sum(mae)/3:.2f}")
print("CTR91 route and two remote regions OK")
upper=Image.new("RGB",(800,480))
signs=Image.new("RGB",(400,720))
for i,name in enumerate(("cry","heal","fire")):
    path=sd/f"{name}91.bgr"
    if len(sys.argv)>1: assert path.stat().st_mtime_ns>=start,path
    sign=Image.frombytes("RGB",(400,240),path.read_bytes(),"raw","BGR")
    signs.paste(sign,(0,i*240))
    assert len(sign.crop((225,0,391,240)).getcolors(400*240))>50,name
signs.save("build/ctr-shared/magic91.png")
assert re.findall(r"CTR91 sign school (\d+)",log)==["22","0","20"]
assert len(re.findall(r"CTR91 sign school \d+ mesh [1-9]\d* sprites [1-9]\d* mapped [1-9]\d* missing 0 ",log))==3
assert len(re.findall(r"CTR91 preview 3 \w+ triangles [1-9]\d* textured [1-9]",log))>=2
armor=Image.frombytes("RGB",(400,240),(sd/"armor91.bgr").read_bytes(),"raw","BGR")
armor.save("build/ctr-shared/armor91.png")
for tab in (2,3):
    names=re.findall(rf"CTR91 card {tab} step \d+ (.+)",log)
    assert len(names)==3 and names[0]==names[2]!=names[1],names
for i,menu in enumerate(("statsmenu","magicmenu","inventorymenu","map")):
    record=re.search(rf"CTR91 menu {i+1} movie (\d+) vertices (\d+)",log)
    assert record and record[1]=="1" and int(record[2])>6,menu
    assert re.search(rf"menu: {menu} closed: .*?, 0 script errors",log),menu
    print(menu,"movie")
    image=Image.frombytes("RGB",(400,240),(sd/f"upper91-{i+1}.bgr").read_bytes(),"raw","BGR")
    if menu=="inventorymenu":
        blade=Image.frombytes("RGB",(400,240),(sd/"blade91.bgr").read_bytes(),"raw","BGR")
        blade.save("build/ctr-shared/blade91.png")
        delta=ImageChops.difference(blade,image).crop((0,0,180,240))
        assert sum(ImageStat.Stat(delta).mean)>1,"blade did not turn"
    assert len(image.getcolors(400*240))>10,menu
    upper.paste(image,(i%2*400,i//2*240))
upper.save("build/ctr-shared/upper91.png")
import struct
sheet = Image.new("RGB",(960,720))
radars=Image.new("RGB",(960,240))
radar_crops=[]
assert log.count("CTR91 radar world 0000003c units 128")==3
for i,name in enumerate(["home91","menu91-1","menu91-2","menu91-3","menu91-4","menu91-5","talk83","remote91","stable91"]):
    pixels=struct.unpack("<76800H",(sd / (name+".raw")).read_bytes())
    assert len(set(pixels))>10, name
    panel=Image.new("RGB",(240,320))
    panel.putdata([((p>>11)*255//31,((p>>5)&63)*255//63,(p&31)*255//31) for p in pixels])
    panel=panel.transpose(Image.Transpose.ROTATE_90)
    sheet.paste(panel,(320*(i%3),240*(i//3)))
    if i in (0,7,8):
        crop=panel.crop((122,67,198,143))
        assert len(crop.getcolors(6400))>10, (name,len(crop.getcolors(6400)))
        radar_crops.append(crop)
        radars.paste(panel,(320*(i%3),0))
for a,b in ((0,1),(0,2),(1,2)):
    diff=sum(ImageStat.Stat(ImageChops.difference(radar_crops[a],radar_crops[b])).mean)/3
    assert diff>2,(a,b,diff)
radars.save("build/ctr-shared/radar91.png")
sheet.save("build/ctr-shared/panels91.png")

