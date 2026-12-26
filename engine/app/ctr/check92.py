import os
import sys
import re
from pathlib import Path
from PIL import Image, ImageChops, ImageStat
from analyze77 import load

sd = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
def upper_file(i):
    return sd/f"upper92-{i}.bgr"
def capture(path):
    raw=path.read_bytes()
    assert len(raw) in (400*240*3,800*240*3), (path,len(raw))
    width=len(raw)//(240*3)
    image=Image.frombytes("RGB",(width,240),raw,"raw","BGR")
    if width==800:
        image.save(f"build/ctr-shared/{path.stem}-wide.png")
        # Compare with the 400-wide baseline at the same pixel aspect ratio.
        image=image.resize((400,240),Image.Resampling.BOX)
    return image
if len(sys.argv)>1:
    start=(int(sys.argv[1])-621355968000000000)*100
    for name in ("arms", "walk", "shop", "lucan", "return", "stable", "remote"):
        path=sd/f"{name}92.bgr"
        assert path.stat().st_mtime_ns>=start,path
    for i in range(1,6):
        for path in (upper_file(i),sd/f"menu92-{i}.raw"):
            assert path.stat().st_mtime_ns>=start,path
log = (sd / "OpenSK93.txt").read_text(encoding="utf-8", errors="replace")
assert re.search(r"CTR93 exit saves and UI released.*CTR91 engine released heap.*CTR91 shutdown heap.*CTR93 exit graphics released",log,re.S),"incomplete shutdown"
assert re.search(r"CTR91 shutdown heap[^\r\n]*failures 0",log),"allocation failures during shutdown"
assert "CTR93 modal choice 1 journal restored" in log,"modal did not return selected answer"
assert "CTR93 save roundtrip PASS" in log,"save/load roundtrip did not pass"
assert "CTR93 settings persist PASS" in log,"settings roundtrip failed"
saved=sd/"3ds/OpenSK58/test93-saves/slot1.oss"
assert saved.stat().st_size>1024,"empty test save"
if len(sys.argv)>1:
    assert saved.stat().st_mtime_ns>=start,"stale test save"
choice=sd/"choice93.raw"
if len(sys.argv)>1:
    assert choice.stat().st_mtime_ns>=start
Image.frombytes("RGB",(240,320),choice.read_bytes(),"raw","BGR;16").transpose(
    Image.Transpose.ROTATE_90).save("build/ctr-shared/choice93.png")
turn=re.search(r"CTR93 LSCR turn ([\d.]+) frames (\d+) triangles (\d+) mapped (\d+)",log)
if turn:
    paths=[sd/n for n in ("load93a.bgr","load93b.bgr","loading93.raw")]
    if len(sys.argv)>1:
        assert all(p.stat().st_mtime_ns>=start for p in paths),"stale loading capture"
    a,b=map(capture,paths[:2])
    diff=sum(ImageStat.Stat(ImageChops.difference(a,b)).mean)
    assert float(turn[1])>.001 and diff>1,(turn[0],diff)
    a.save("build/ctr-shared/load93a.png")
    b.save("build/ctr-shared/load93b.png")
    tip=Image.frombytes("RGB",(240,320),paths[2].read_bytes(),"raw","BGR;16")
    tip.transpose(Image.Transpose.ROTATE_90).save("build/ctr-shared/loading93.png")
    print(turn[0],"RGB difference",round(diff,2))
else:
    print("CTR93 LSCR rotation not verified")
assert "app: audio ok, 5/5 packs" in log
assert "soundscape: 50 music types, 258 tracks" in log
assert "CTR audio OpenDSP" in log
assert "audio: cannot open" not in log and "menu: no sound" not in log
assert "audio: no memory" not in log and "CTR bulk alloc failed" not in log
close = re.search(r"CTR audio close writes (\d+) dropped (\d+)", log)
assert close and int(close[1]) > 1000 and int(close[2]) == 0, close
assert re.search(r"CTR audio close writes \d+ dropped 0 drained 0\b", log)
channels = re.search(r"CTR96 DSP music blocks (\d+) drained (\d+) ambient (\d+) sfx (\d+) speech (\d+) ui (\d+) peak (\d+)", log)
if channels:
    assert int(channels[2]) == 0 and 0 < int(channels[7]) <= 10, channels[0]
    print(channels[0])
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
rows = load(sd / "OpenSK93.csv")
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
    assert int(match[3])<=5120
    print(match[0])
dyn = re.search(r"CTR92 dynamic skin (\d+) fx (\d+) sprites (\d+) calls (\d+) verts (\d+)/(\d+)/(\d+) missing (\d+) actors (\w+)", log)
assert dyn, "CTR92 dynamic line missing"
assert int(dyn[8]) == 0, "Dynamic texture skips: inspect CTR93 texture skip in azahar.log"
assert "particles.emitters_full" not in log, "Particle emitter pool exhausted on route"
assert all(int(dyn[i])>0 for i in range(1,5)) and dyn[9]=="engine", dyn[0]
print(dyn[0])
draws=re.search(r"CTR93 draws player (\d+) other skins (\d+) animated FX (\d+) falloff (\d+) palette (\d+)",log)
assert draws and all(int(n)>0 for n in draws.groups()), draws and draws[0]
assert int(draws[1])+int(draws[2])==int(dyn[1])
print(draws[0])
if "CTR93 wide on:" in log:
    for frame in ("arms","shop","lucan","upper92-1"):
        name=frame if frame.startswith("upper") else frame+"92"
        assert (sd/f"{name}.bgr").stat().st_size==800*240*3,name
    assert re.search(r"CTR93 wide frames [1-9]\d* fallback 0 switches \d+ active 1 requested 1",log)
assert "app: mounted sdmc:/3ds/OpenSK58/particles.osk" in log
assert "app: mounted sdmc:/3ds/OpenSK58/magicfx.osk" in log
assert "app: mounted sdmc:/3ds/OpenSK58/sky.osk" in log
assert "body: 3rd ok (5 meshes), 1st ok (2 meshes)" in log
arms = capture(sd/"arms92.bgr")
arms.save("build/ctr-shared/arms92.png")
if "FPS overlay 1" in log:
    # Check the three fixed glyphs in the final, post-upscale framebuffer.
    for i,rows in enumerate(((7,4,6,4,4),(7,5,7,4,4),(7,4,7,1,7))):
        for y,bits in enumerate(rows):
            for x in range(3):
                px=arms.getpixel((27+i*8+x*2,7+y*2))
                assert (sum(px)>384)==bool(bits&(4>>x)),("FPS overlay",i,x,y,px)
    print("CTR93 top FPS glyphs OK")
assert len(arms.getcolors(400*240))>300
for name in ("walk", "lucan", "return", "stable", "remote"):
    image = capture(sd/f"{name}92.bgr")
    image.save(f"build/ctr-shared/{name}92.png")
    assert len(image.getcolors(400*240))>300, name
    if name=="walk":
        # Two frames after the draw, the sword and right hand should have moved.
        diff=ImageChops.difference(arms,image).crop((280,120,400,240)).convert("L")
        moving=sum(diff.histogram()[12:])
        assert moving>100, f"equipment appears frozen: {moving} changed pixels"
        print("equipment motion pixels",moving)
    previous_path = Path(f"build/ctr-shared/{name}91.png")
    if previous_path.is_file():
        previous = Image.open(previous_path).convert("RGB")
        mae = ImageStat.Stat(ImageChops.difference(image, previous)).mean
        assert sum(mae)/3 < 45, (name, mae)
        print(f"{name}92 vs 91 RGB MAE R {mae[0]:.2f} G {mae[1]:.2f} B {mae[2]:.2f} RGB {sum(mae)/3:.2f}")
    else:
        print(f"{name}92: historical {name}91.png unavailable; MAE comparison skipped")
print("CTR92 route and two remote regions OK")
pose=re.search(r"CTR93 Lucan pose samples (\d+) changed (\d+) peak bones (\d+)/(\d+) meshes (\d+) unmapped (\d+)",log)
assert pose and int(pose[2])>=10 and int(pose[3])>=2 and int(pose[5]),"Lucan pose did not animate"
print(pose[0])
for stem in ("npc93a","npc93b","barrow93","fire93","beam93"):
    path=sd/f"{stem}.bgr"
    if len(sys.argv)>1: assert path.stat().st_mtime_ns>=start,path
    capture(path).save(f"build/ctr-shared/{stem}.png")
world=re.search(r"CTR93 world fire (\d+) beams (\d+)",log)
assert world and all(int(v)>0 for v in world.groups()),"No fire or light beam submissions"
print(world[0])
if (sd/"3ds/OpenSK58/dialoguemenu.oswz").is_file():
    overlay=re.search(r"CTR93 dialoguemenu overlay vertices ([1-9]\d*)",log)
    assert overlay,"Dialogue SWF did not submit geometry"
    assert re.search(r"menu: dialoguemenu closed: .*?, 0 script errors",log),"Dialogue script error or missing close"
    print(overlay[0])
colors=re.search(r"CTR93 actor colors FaceGen ([1-9]\d*) skin ([1-9]\d*) hair ([1-9]\d*)",log)
assert colors,"Missing actor shading evidence"
print(colors[0])
combat=re.search(r"CTR93 combat PASS .*sword_hit 1 .*stances great 1 battle 1 onehand 1 spell \w+ cast 1 spent 1 captures 5",log)
assert combat,"Missing combat or casting evidence"
print(combat[0])
for stem in ("sword","great","battle","onehand","cast"):
    path=sd/f"{stem}93.bgr"
    if len(sys.argv)>1: assert path.stat().st_mtime_ns>=start,path
    capture(path).save(f"build/ctr-shared/{stem}93.png")
weather=Image.new("RGB",(400,720))
for i,name in enumerate(("rain","snow","night")):
    path=sd/f"{name}93.bgr"
    if len(sys.argv)>1: assert path.stat().st_mtime_ns>=start,path
    image=capture(path)
    weather.paste(image,(0,i*240))
    line=re.search(fr"CTR93 sky stage {8+i} weather (\w+) precipitation (\S+) cover (\S+) type (-?\d+) texture (\d+) quads (\d+) stars (\d+)",log)
    assert line,name
    print(line[0])
    if i<2:
        assert int(line[1],16)==0xc8220+i and int(line[4])==i and int(line[5])==1 and int(line[6])>0,line[0]
    else:
        assert int(line[7])>0 and int(line[6])==0,line[0]
weather.save("build/ctr-shared/weather93.png")
camera=sd/"camera93.bgr"
if len(sys.argv)>1: assert camera.stat().st_mtime_ns>=start,camera
capture(camera).save("build/ctr-shared/camera93.png")
for form in ("0005592d","000b94ed","000b94fc"):
    assert f"00000014 has visual effect {form}" in log.lower(), form
sprites=re.search(r"CTR93 camera sprites fog (\d+) fluff (\d+) needles (\d+)",log)
assert sprites and all(int(n)>0 for n in sprites.groups()),sprites and sprites[0]
assert "visual.camera_fx_undrawn" not in log
print(sprites[0])
upper=Image.new("RGB",(800,720))
assert "CTR93 journal selected 00039645 MS13 stage 10" in log,"Missing Golden Claw journal selection"
assert not re.search(r"native.nohook\s+OSK_QDO 58\b",log),"Missing startup quest callback"
signs=Image.new("RGB",(400,720))
for i,name in enumerate(("cry","heal","fire")):
    path=sd/f"{name}92.bgr"
    if len(sys.argv)>1: assert path.stat().st_mtime_ns>=start,path
    sign=capture(path)
    signs.paste(sign,(0,i*240))
    assert len(sign.crop((225,0,391,240)).getcolors(400*240))>50,name
signs.save("build/ctr-shared/magic92.png")
assert re.findall(r"CTR91 sign school (\d+)",log)==["22","0","20"]
assert len(re.findall(r"CTR91 sign school \d+ mesh [1-9]\d* sprites [1-9]\d* mapped [1-9]\d* missing 0 ",log))==3
assert len(re.findall(r"CTR91 preview 3 \w+ triangles [1-9]\d* textured [1-9]",log))>=2
armor=capture(sd/"armor92.bgr")
armor.save("build/ctr-shared/armor92.png")
for tab in (2,3):
    names=re.findall(rf"CTR91 card {tab} step \d+ (.+)",log)
    assert len(names)==3 and names[0]==names[2]!=names[1],names
assert "CTR95 skills sky ready 1" in log, "skill constellations did not load"
map3d=re.search(r"CTR93 map 3D ([1-9]\d*) triangles (\d+) KiB",log)
assert map3d, "3D map mesh was not built"
print(map3d[0])
for i,menu in enumerate(("statsmenu","magicmenu","inventorymenu","map","quest_journal")):
    record=re.search(rf"CTR91 menu {i+1} movie (\d+) vertices (\d+)",log)
    assert record and record[1]=="1" and int(record[2])>6,menu
    assert re.search(rf"menu: {menu} closed: .*?, 0 script errors",log),menu
    print(menu,"movie")
    image=capture(upper_file(i+1))
    if menu=="quest_journal": image.save("build/ctr-shared/journal93.png")
    if menu=="inventorymenu":
        blade=capture(sd/"blade92.bgr")
        blade.save("build/ctr-shared/blade92.png")
        delta=ImageChops.difference(blade,image).crop((0,0,180,240))
        assert sum(ImageStat.Stat(delta).mean)>1,"blade did not turn"
    assert len(image.getcolors(400*240))>10,menu
    upper.paste(image,(i%2*400,i//2*240))
upper.save("build/ctr-shared/upper92.png")
import struct
sheet = Image.new("RGB",(960,720))
radars=Image.new("RGB",(960,240))
radar_crops=[]
assert log.count("CTR91 radar world 0000003c units 128")==3
for i,name in enumerate(["home92","menu92-1","menu92-2","menu92-3","menu92-4","menu92-5","talk83","remote92","stable92"]):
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
radars.save("build/ctr-shared/radar92.png")
sheet.save("build/ctr-shared/panels92.png")

# Request-driven menus: real SWF, a state-changing action, clean close.
for tag in ("book","lock","craft","container","barter"):
    assert f"CTR93 request {tag} PASS" in log, f"request menu {tag} failed"
for menu in ("bookmenu","lockpickingmenu","craftingmenu","containermenu","bartermenu"):
    assert re.search(rf"menu: {menu} closed: .*?, 0 script errors", log), menu
menu_caps={}
for stem in ("book","bookturn","lock","craft","craftdone","container","barter"):
    path=sd/f"{stem}93.bgr"
    if len(sys.argv)>1:
        assert path.stat().st_mtime_ns>=start,path
    image=capture(path)
    assert len(image.getcolors(400*240))>10, stem
    image.save(f"build/ctr-shared/{stem}93.png")
    menu_caps[stem]=image
book_diff=sum(ImageStat.Stat(ImageChops.difference(menu_caps["book"],menu_caps["bookturn"])).mean)/3
assert book_diff>0.05, f"book page did not turn: {book_diff}"
print("CTR93 request menus PASS (book page RGB MAE",round(book_diff,2),")")

