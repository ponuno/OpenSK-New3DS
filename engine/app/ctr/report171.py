"""Compare CTR171 with matched windows and separate all-route work counters."""
import re
import statistics
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageStat
from compare161 import compare


def report(root, route):
    compare(root,route,"r")
    runs = [root/route,root/(route+"r")]
    for mode, folder in enumerate(runs):
        text = (folder/"run.log").read_text(errors="replace")
        counters = re.search(r"CTR171 whole (\d+) merged (\d+) indices (\d+) relocated (\d+) large (\d+)",text)
        whole,merged,indices,relocated,large = map(int,counters.groups())
        if bool(mode)!=bool(merged) or merged>whole:
            raise ValueError(f"{folder}: unexpected batch counters")
        frames = int(re.search(r"CTR91 play end frames (\d+)",text)[1])
        copied = int(re.search(r"CTR91 index hits .* copied (\d+)",text)[1])
        avoided = int(re.search(r"CTR91 packets hits .* avoided (\d+)",text)[1])
        wait = float(re.search(r"CTR122 late \d+ avg wait ([\d.]+)",text)[1])
        print("frames",frames,"copied/frame",round(copied/frames),"avoided/frame",round(avoided/frames),
              "merged/frame",round(merged/frames,1),"avg skin wait ms",wait)
        samples = "\n".join(line for line in text.splitlines() if "CTR144 frame" in line)
        for field in ("batches","packets","join","flush","static","skinwait","dynamic"):
            vals = list(map(int,re.findall(rf" {field} (\d+)",samples)))
            print(field,statistics.median(vals),end=" ")
        print()
    pattern = {"Cart":"cart96-*","Solitude":"solitude96-*","Dungeon":"room117-*"}[route.split("-")[0]]
    shots = sorted((p.name for p in runs[0].glob(pattern+".bgr")),key=lambda name:int(Path(name).stem.split("-")[-1]))
    if len(shots)<3:
        raise ValueError("Missing frames")
    sheet = Image.new("RGB",(800,240*len(shots)))
    for i,name in enumerate(shots):
        pair = []
        for j,folder in enumerate(runs):
            image = Image.frombytes("RGB",(400,240),(folder/name).read_bytes(),"raw","BGR")
            sheet.paste(image,(400*j,240*i))
            pair.append(image.crop((0,20,400,240)))
        diff = ImageStat.Stat(ImageChops.difference(*pair))
        print(name,"mean absolute channel difference",round(sum(diff.mean)/3,3))
    sheet.save(root/(route+"-batches.png"))


if __name__=="__main__":
    for route in sys.argv[2:]:
        report(Path(sys.argv[1]),route)
