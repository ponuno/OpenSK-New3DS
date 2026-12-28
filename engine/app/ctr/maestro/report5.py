"""Verify the single Lab 5 run including completed tests before interruption."""
import argparse
import csv
import math
from pathlib import Path
from statistics import median
import struct
import sys

from report import image, require

FRAME = struct.Struct("<16384I")
PATHS = ("indexed", "expand", "cpu", "gs")
TIMING = (0,1,2,3,3,2,1,0)
PLAN = [("static",32,0),("static",32,0),("walk",32,1)] + [
    (mode,n,spread) for mode in ("static","wind","walk") for n in (128,512) for spread in (0,1)]


def differences(words,ref,expanded):
    delta = invalid = 0
    for a,b in zip(words,ref):
        if a==b:
            continue
        delta += 1
        if not (a&255) or (a&255)!=(b&255) or any(
                abs(((a>>s)&255)-((b>>s)&255))>1 for s in (8,16,24)):
            invalid += 1
    gs_delta = sum(a!=b for a,b in zip(words,expanded)) if expanded is not None else 0
    return delta,invalid,gs_delta


def read(path, partial=False):
    lines = (path/"events.csv").read_text(encoding="ascii").splitlines()
    complete = bool(lines and lines[-1].startswith("end,complete,"))
    require(complete != partial, "Use --partial only for an interrupted run")
    cases = PLAN
    if partial:
        ends = [i for i,line in enumerate(lines) if line.startswith(("pass,","skip,"))]
        require(ends, f"No completed test. Last events: {lines[-3:]}")
        lines = lines[:ends[-1]+1]
        cases = PLAN[:len(ends)]
    rows = iter(csv.reader(lines))
    header = next(rows,[])
    require(len(header)==6 and header[0]=="lab" and header[1] in ("5","5.1") and header[3]=="all", "Bad header")
    results = []
    images = samples = skipped = 0

    def expect(*parts):
        row = next(rows,[])
        require(row==list(map(str,parts)), f"Expected {parts}, got {row}")

    with (path/"frames.bin").open("rb") as raw:
        for test,case in enumerate(cases):
            expect("test",test,*case)
            bounds = []
            for f in range(10):
                row = next(rows,[])
                require(len(row)==6 and row[:2]==["bounds",str(f)], f"Bad bounds {row}")
                levels = tuple(map(int,row[2:]))
                require(min(levels)>=0 and sum(levels)==case[1], f"Invalid counts {levels}")
                bounds.append(levels)
            frames, issues = [], []
            times = [[],[],[],[]]
            for pose in ((0,) if case[0]=="static" else (0,7)):
                for v in range(4):
                    expect("begin",len(frames),v)
                    data = raw.read(FRAME.size)
                    require(len(data)==FRAME.size, f"Short frame {images}")
                    if v==0:
                        ref = FRAME.unpack(data)
                    words = FRAME.unpack(data)
                    checksum = 2166136261
                    for pixel in words:
                        checksum = ((checksum ^ pixel)*16777619) & 0xffffffff
                    area = sum(bool(w&255) for w in words)
                    if v==1:
                        expanded = words
                    delta,invalid,gs_delta = differences(words,ref,expanded if v>=2 else None)
                    extra = (invalid,gs_delta) if header[1]=="5.1" else ()
                    expect("image",images,pose,v,area,delta,f"{checksum:08x}",*extra)
                    if not area or (delta if not extra else invalid or gs_delta or delta*100>area):
                        issues.append(f"{pose}/{PATHS[v]}: area {area}, delta {delta}, invalid {invalid}, GS delta {gs_delta}")
                    frames.append(data)
                    images += 1
            if issues:
                expect("skip",test)
                skipped += 1
            else:
                if test>=3:
                    for block,v in enumerate(TIMING,len(frames)):
                        expect("begin",block,v)
                        for i in range(10):
                            row = next(rows,[])
                            require(len(row)==6 and row[:2]==["time",str(i)],f"Bad sample {row}")
                            value = tuple(map(float,row[2:]))
                            require(all(math.isfinite(x) and x>=0 for x in value) and value[3]>0,
                                    f"Invalid timing {row}")
                            times[v].append(value)
                            samples += 1
                expect("pass",test)
            if len(frames)==8 and frames[0]==frames[4]:
                issues.append("two animation poses identical")
            results.append((case,frames,times,issues,bounds))
        if not partial:
            require(not raw.read(1),"Trailing frame data")
            expect("end","complete",len(results),images,samples,skipped)
    require(next(rows,None) is None,"Trailing events")
    return results,images,samples


def stats(series):
    prep,cpu,queue,elapsed = zip(*series)
    return [median(prep),median(cpu),median(queue),sorted(queue)[18],
            median(elapsed),sorted(elapsed)[18],median(elapsed[:10]),median(elapsed[10:])]


def render(path,partial=False):
    results,images,samples = read(path,partial)
    prefix = "partial-" if partial else ""
    issues = sum(bool(r[3]) for r in results)
    title = f"{prefix}Lab 5: {len(results)} tests, {images} images, {samples} samples, {issues} anomalies"
    page = ['<!doctype html><meta charset="utf-8"><title>OpenSK Lab 5</title>',
            '<style>body{font:15px system-ui;background:#122233;color:white;margin:2em}'
            'td,th{padding:.5em;border:1px solid #456}table{border-collapse:collapse}'
            'th{position:sticky;top:0;background:#234}</style>', '<h1>'+title+'</h1>',
            '<p>Elapsed p50 / p95 in ms, including preparation and queue wait. '
            'Gold: pixel differences from indexed. Emulator times do not predict console speed.</p>',
            '<table><tr><th>Scene<th>Indexed<th>Expand<th>CPU filter<th>GS filter<th>Checks</tr>']
    with (path/(prefix+"results.csv")).open("w",newline="",encoding="utf-8") as f:
        out = csv.writer(f)
        fields = "prep50 cpu50 queue50 queue95 elapsed50 elapsed95 first50 second50".split()
        out.writerow(["test","mode","count","spread","issues","mean_rejected","mean_far","mean_mid","mean_near","expand_delta_px"]+
                     [p+"_"+c for p in PATHS for c in fields]+["gs_vs_"+p+"_pct" for p in PATHS[:3]])
        for test,((mode,count,spread),frames,times,problems,bounds) in enumerate(results):
            rows = [stats(s) for s in times] if times[0] and not problems else []
            savings = [round(100*(1-rows[3][4]/row[4]),3) for row in rows[:3]]
            note = "; ".join(problems)
            means = [sum(col)/10 for col in zip(*bounds)]
            delta = sum(a!=b for j in range(0,len(frames),4) for a,b in
                        zip(FRAME.unpack(frames[j]),FRAME.unpack(frames[j+1])))
            out.writerow([test,mode,count,spread,note,*means,delta]+([x for row in rows for x in row]+savings if rows else [""]*35))
            page.append(f'<tr><td>{test+1}. {mode} / {count} / {"wide" if spread else "central"}')
            page.append(f"<br>CPU estimate: {means[0]:.1f} rejected<br>far / mid / near: "
                        + " / ".join(f"{n:.1f}" for n in means[1:]))
            for v in range(4):
                cell = "<td>"
                for j in range(0,len(frames),4):
                    data,ref = frames[j+v],frames[j]
                    cell += image(data,size=128)
                    if data!=ref:
                        cell += image(data,ref,size=128)
                if rows:
                    cell += f"<br>{rows[v][4]:.4f} / {rows[v][5]:.4f}"
                page.append(cell)
            page.append("<td>"+(note or "OK")+"</tr>")
    output = path/(prefix+"report.html")
    output.write_text("\n".join(page)+"</table>",encoding="utf-8")
    print(title,output)
    return 2 if issues else 0


if __name__=="__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run",type=Path)
    parser.add_argument("--partial",action="store_true")
    args = parser.parse_args()
    try:
        sys.exit(render(args.run,args.partial))
    except (OSError,ValueError,csv.Error) as exc:
        sys.exit(f"INVALID: {exc}")
