"""Verify city gating, CPU skin work distribution and matched Azahar windows."""
from pathlib import Path
import re
import sys
from PIL import Image, ImageChops, ImageStat
from compare161 import compare


def report(root, route):
    flag = "m" if route.endswith("s") else "s"
    compare(root,route,flag)
    runs = [root/route,root/(route+flag)]
    city = route.startswith("Solitude-")
    if city and flag=="s":
        compare(root,route[:-1],"r")
        runs.insert(0,root/route[:-1])
    for folder in runs:
        text = (folder/"run.log").read_text(errors="replace")
        flags = folder.name.split("-")[-1]
        whole = int(re.search(r"CTR171 whole (\d+)",text)[1])
        if bool(whole)!=(city and "r" in flags):
            raise ValueError(f"{folder}: unexpected city optimization")
        stats = re.search(r"CTR172 frames (\d+) starts (\d+) core2 (\d+) core3 (\d+) overflow (\d+)",text)
        frames,starts,c2,c3,overflow = map(int,stats.groups())
        if ("s" not in flags and any((frames,starts,c2,c3,overflow))) or ("s" in flags and not city and not c3):
            raise ValueError(f"{folder}: unexpected helper counters")
        wait = float(re.search(r"CTR122 late \d+ avg wait ([\d.]+)",text)[1])
        print(flags,"queued frames",frames,"starts",starts,"core3 share %.1f%%"%(100*c3/max(c2+c3,1)),
              "overflow",overflow,"avg skin wait ms",wait)
        if flag=="m":
            jobs = re.search(r"CTR173 palettes (\d+)/(\d+) bones (\d+)/(\d+) packed (\d+)/(\d+)",text)
            p2,p3,b2,b3,v2,v3 = map(int,jobs.groups())
            if bool(p2+p3)!=("m" in flags) or ("m" in flags and not city and not b3):
                raise ValueError(f"{folder}: unexpected palette distribution")
            print("palettes",p2,p3,"bones",b2,b3,"packed vertices",v2,v3,
                  "stage ms",re.findall(r"CTR105 skin stage ([\d.]+)",text))
    pattern = "solitude96-*.bgr" if city else "cart96-*.bgr"
    shots = sorted((p.name for p in runs[0].glob(pattern)),key=lambda name:int(Path(name).stem.split("-")[-1]))
    if len(shots)!=3:
        raise ValueError("Incomplete captures")
    sheet = Image.new("RGB",(len(runs)*400,240*len(shots)))
    for i,name in enumerate(shots):
        pair = []
        for j,folder in enumerate(runs):
            image = Image.frombytes("RGB",(400,240),(folder/name).read_bytes(),"raw","BGR")
            sheet.paste(image,(400*j,240*i))
            pair.append(image.crop((0,20,400,240)))
        diff = ImageStat.Stat(ImageChops.difference(*pair[-2:]))
        print(name,"mean absolute channel difference",round(sum(diff.mean)/3,3))
    sheet.save(root/(route+"-skin.png"))


if __name__=="__main__":
    for route in sys.argv[2:]:
        report(Path(sys.argv[1]),route)
