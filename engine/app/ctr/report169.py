"""Compare CTR169 runs and write side-by-side captures for each route."""
from pathlib import Path
import re
import sys
from PIL import Image, ImageStat, ImageChops
from compare161 import compare


def report(root, route):
    compare(root,route,"u")
    runs = [root/route,root/(route+"u")]
    for folder in runs:
        text = (folder/"run.log").read_text(errors="replace")
        stride = int(re.search(r"CTR169 stride (\d+)",text)[1])
        batches = [int(x) for x in re.findall(r"CTR144 frame \d+ room \d+ batches (\d+)",text)]
        free = int(re.search(r"CTR91 LAND baked \d+ free (\d+) KiB",text)[1])
        print(stride,"bytes, batches/sampled frame",round(sum(batches)/len(batches),2),"linear KiB after init",free)
    pattern = {"Cart":"cart96-*","Solitude":"solitude96-*","Dungeon":"room117-*"}[route.split("-")[0]]
    shots = sorted(p.name for p in runs[0].glob(pattern+".bgr"))
    assert len(shots)>=3
    sheet = Image.new("RGB",(800,240*len(shots)))
    for i,name in enumerate(shots):
        pair = []
        for j,folder in enumerate(runs):
            image = Image.frombytes("RGB",(400,240),(folder/name).read_bytes(),"raw","BGR")
            sheet.paste(image,(400*j,240*i))
            pair.append(image.crop((0,20,400,240)))
        diff = ImageStat.Stat(ImageChops.difference(*pair))
        print(name,"mean absolute channel difference",round(sum(diff.mean)/3,3))
    sheet.save(root/(route+"-uv.png"))


if __name__=="__main__":
    for name in sys.argv[2:]:
        report(Path(sys.argv[1]),name)
