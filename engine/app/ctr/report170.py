"""Summarize paired page runs from separate output folders, with frame captures."""
from pathlib import Path
import re
import statistics
import sys
from PIL import Image, ImageChops, ImageStat
from compare161 import compare


def report(before, after, route):
    compare(before, route, "p", after)
    runs = [before/route, after/(route+"p")]
    for mode, folder in enumerate(runs):
        text = (folder/"run.log").read_text(errors="replace")
        counters = re.search(r"CTR170 pool (\d+) loads (\d+) hits (\d+) draws (\d+) indices (\d+) resets (\d+)", text)
        pool, loads, hits, draws, indices, resets = map(int,counters.groups())
        if bool(mode)!=bool(draws) or (mode and not (pool and loads)):
            raise ValueError(f"{folder}: inactive or unexpected native pages")
        if mode and not hits:
            print("WARNING: no page reuse; this run only measures page uploads")
        frames = int(re.search(r"CTR91 play end frames (\d+)",text)[1])
        triangles = int(re.search(r"CTR91 triangles .* sent (\d+)",text)[1])
        copied = int(re.search(r"CTR91 index hits .* copied (\d+)",text)[1])
        print(folder.name, "triangles/frame",round(triangles/frames),
              "copied indices/frame",round(copied/frames),"native draws/frame",round(draws/frames,2),
              "page share %.2f%%"%(100*indices/(3*triangles)), "hits %.2f%%"%(100*hits/max(1,hits+loads)), "resets",resets)
        samples = "\n".join(line for line in text.splitlines() if "CTR144 frame" in line)
        for field in ("batches","cache","vertices","packets","flush","static"):
            vals = list(map(int,re.findall(rf" {field} (\d+)",samples)))
            print(field,statistics.median(vals),end=" ")
        print()
    shots = sorted(p.name for p in runs[0].glob("*96-*.bgr"))
    if not shots:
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
    sheet.save(after/(route+"-pages.png"))


if __name__=="__main__":
    report(Path(sys.argv[1]),Path(sys.argv[2]),sys.argv[3])
