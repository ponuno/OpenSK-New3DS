"""Compare matched Azahar windows for test160/test176, profile 4 on and off."""
from pathlib import Path
import re
import sys

from target158 import windows


def load(path, version, profile, route):
    text = path.read_text(errors="replace")
    def require(pattern):
        m = re.search(pattern, text)
        if not m:
            raise ValueError(f"{path}: missing {pattern}")
        return m

    require(rf"CTR144 enabled {profile}\b")
    if bool("CTR144 frame " in text) != bool(profile):
        raise ValueError(f"{path}: unexpected sampling")
    require(r"CTR160 mode 1 target 1 created 1 set 00000000 query 00000000 limit 30")
    require(r"CTR151 attempts 0 generated 0 ")
    require(r"CTR91 shutdown heap .* failures 0\b")
    require(r"CTR93 exit graphics released")
    if re.search(r"CTR91 GPU timeout|CTR148 incomplete queue|CTR96 memory KiB .*failures [1-9]",text):
        raise ValueError(f"{path}: GPU, queue or allocation error")
    if route == "Dungeon":
        for cell in ("0005de24","000371de"):
            require(f"CTR117 arrival {cell} ready")
    if version == 176:
        require(r"CTR176 mode 1 aliases [1-9]\d* .* checked 0 errors 0\b")
        require(r"CTR175 rag frames " + (r"[1-9]\d*" if route=="Dungeon" else "0") + r" jobs \d+ sun absent [1-9]")
        require(r"CTR161 lists " + ("0" if route=="Dungeon" else r"[1-9]\d*") + " cards")
    elif "CTR176 mode" in text or "CTR161 lists" in text:
        raise ValueError(f"{path}: unexpected binary")
    frames,ms = map(int,require(r"CTR91 play end frames (\d+) elapsed (\d+) ms empty 0 IO errors 0\b").groups())
    rejected = int(require(r"CTR91 audio end .*underruns 0 dropped 0 rejected (\d+) errors 0\b")[1])
    groups = windows(text)
    if set(groups) != {("400x240/400x240",0)}:
        raise ValueError(f"{path}: mixed or incorrect mode")
    rows = next(iter(groups.values()))
    if len(rows)<2 or not rows[0][2]:
        raise ValueError(f"{path}: incomplete timing windows")
    return rows,(frames,ms,rejected)


def run(root,route):
    result = []
    for version in (160,176):
        for profile in (1,0):
            flags = "CBNTKRMQJ8934512a"
            if not profile:
                flags = flags.replace("4","")
            if version == 176:
                flags += "crsvdq" if route=="Dungeon" else "cHrsvq"
            result.append(load(root/str(version)/(route+"-"+flags)/"run.log",version,profile,route))
    return result


def report(roots,route):
    series = [run(root,route) for root in roots]
    n = min(len(rows) for runs in series for rows,_ in runs)
    print(route, n*100,"ticks per run, columns: 160+4 160-4 176+4 176-4")
    for root,runs in zip(roots,series):
        print(root.name,"frames/ms/rejected:", *("/".join(map(str,stats)) for _,stats in runs))
    for skip in (0,1):
        for j,runs in enumerate(series):
            fps = [(n-skip)/sum(1/r[0] for r in rows[skip:n]) for rows,_ in runs]
            print(roots[j].name,"warm" if skip else "all",*(f"{x:.2f}" for x in fps),
                  "over40",*(sum(r[1] for r in rows[skip:n]) for rows,_ in runs))
        ms = [sum(1000/r[0] for runs in series for r in runs[i][0][skip:n])/
              ((n-skip)*len(series)) for i in range(4)]
        print("pooled", "warm" if skip else "all",*(f"{1000/t:.2f}" for t in ms))
        for i,k,label in ((0,1,"160 drop 4"),(2,3,"176 drop 4"),(0,2,"both on"),
                          (1,3,"both off"),(0,3,"hardware flags to 176 off")):
            print(f"  {label}: {100*(ms[i]/ms[k]-1):+.2f}% saved {ms[i]-ms[k]:+.3f} ms")


if __name__=="__main__":
    if len(sys.argv)<2:
        raise SystemExit("usage: report177.py build/ctr-177 [build/ctr-177b]")
    for name in ("Cart","Solitude","Dungeon"):
        report(list(map(Path,sys.argv[1:])),name)
