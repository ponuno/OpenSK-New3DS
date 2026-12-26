"""Archive a completed Azahar replay, then compare the same scenes after relinking."""
import hashlib
import os
from pathlib import Path
import re
import shutil
from statistics import median
import sys
from PIL import Image, ImageChops, ImageStat
from analyze77 import load

root=Path("build/ctr-shared")
sd=Path(os.environ["APPDATA"])/"Azahar/sdmc"
frames=("arms92","npc93a","npc93b","sword93","great93","battle93","cast93")
base=root/"skin-before"
after=root/"skin-after"

def snapshot(folder):
    log=(root/"azahar.log").read_text(encoding="utf-8",errors="replace")
    assert "CTR93 combat PASS" in log and "CTR91 play end frames" in log
    csv=sd/"OpenSK93.csv"
    assert len(load(csv))==int(re.search(r"trace rows (\d+)",log)[1])
    folder.mkdir(exist_ok=True)
    shutil.copyfile(csv,folder/"trace.csv")
    shutil.copyfile(root/"azahar.log",folder/"replay.log")
    (folder/"cia.sha256").write_text(hashlib.sha256((root/"OpenSK93.cia").read_bytes()).hexdigest())
    for frame in frames:
        raw=(sd/(frame+".bgr")).read_bytes()
        assert len(raw)==800*240*3
        image=Image.frombytes("RGB",(800,240),raw,"raw","BGR")
        image.resize((400,240),Image.Resampling.BOX).save(folder/(frame+".png"))

def stats(folder):
    rows=load(folder/"trace.csv")
    print(folder.name,(folder/"cia.sha256").read_text())
    for mode,label in ((1,"exterior"),(2,"interior")):
        group=[r for r in rows if r["mode"]==mode]
        print(label,len(group),"frames, median ms",
              {k:round(median(r[k] for r in group)/1000,2) for k in ("models","render","total")},
              "FPS at median interval",round(1e6/median(r["total"] for r in group),2))

if sys.argv[1:]==["before"]:
    snapshot(base)
    stats(base)
elif sys.argv[1:]==["after"]:
    snapshot(after)
    stats(base)
    stats(after)
    sheet=Image.new("RGB",(800,len(frames)*240))
    for i,frame in enumerate(frames):
        a,b=[Image.open(folder/(frame+".png")) for folder in (base,after)]
        sheet.paste(a,(0,i*240))
        sheet.paste(b,(400,i*240))
        diff=ImageChops.difference(a,b).crop((0,24,400,240))
        print(frame,"RGB MAE excluding FPS",round(sum(ImageStat.Stat(diff).mean)/3,3))
    sheet.save(root/"skin-comparison.png")
else:
    sys.exit("compare_skin93.py before|after")
