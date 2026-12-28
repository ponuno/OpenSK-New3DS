"""Verify Lab 6 images, timings and memory counters, including interrupted runs."""
import argparse
import csv
import math
from pathlib import Path
from statistics import median
import struct
import sys

from report import image, require

FRAME = struct.Struct("<16384I")
PATHS = ("vs","gs","vs_swap","gs_swap")
ORDER = (0,1,2,3,3,2,1,0)
PLAN = [(24,0,1)]*3 + [(n,wind,d) for wind in (0,1) for n in (96,384) for d in (3,6,12)]


def compare(words,ref,same):
    area = delta = mask = swap = peak = 0
    checksum = 2166136261
    for a,b,c in zip(words,ref,same):
        checksum = ((checksum^a)*16777619)&0xffffffff
        area += bool(a&255)
        swap += a!=c
        if a!=b:
            delta += 1
            mask += bool(a&255)!=bool(b&255)
            for shift in (0,8,16,24):
                peak = max(peak,abs(((a>>shift)&255)-((b>>shift)&255)))
    return area,delta,mask,swap,peak,f"{checksum:08x}"


def read(path,partial=False):
    lines = (path/"events.csv").read_text(encoding="ascii").splitlines()
    complete = bool(lines and lines[-1].startswith("end,complete,"))
    require(complete != partial, f"Check --partial and last events: {lines[-3:]}")
    cases = PLAN
    if partial:
        ends = [i for i,line in enumerate(lines) if line.startswith(("pass,","review,"))]
        require(ends, f"No completed test. Last events: {lines[-3:]}")
        lines = lines[:ends[-1]+1]
        cases = PLAN[:len(ends)]
    rows = iter(csv.reader(lines))
    header = next(rows,[])
    require(len(header)==6 and header[:2]==["lab","6"] and header[3]=="all","Bad header")
    keys = set()
    for kind,nv in ((1,12),(2,12),(17,16)):
        row = next(rows,[])
        require(len(row)==5 and row[:3]==["asset",str(kind),str(nv)] and
                0<int(row[3])<255 and len(row[4])==16 and int(row[4],16)>0,"Bad plant record")
        keys.add(row[4])
    require(len(keys)==3,"Missing material variation")
    row = next(rows,[])
    require(len(row)==5 and row[0]=="linear","Missing memory counters")
    memory = tuple(map(int,row[1:]))
    require(memory[3]==262144 and all(x>=y for x,y in zip(memory,(98304,215040,6912))),
            f"Unexpected linear allocations: {memory}")

    def expect(*parts):
        row = next(rows,[])
        require(row==list(map(str,parts)), f"Expected {parts}, got {row}")

    results = []
    images = samples = reviews = 0
    with (path/"frames.bin").open("rb") as raw:
        for test,(n,wind,draws) in enumerate(cases):
            nv = (12,12,16)[test]*n if test<3 else n//3*40
            expect("test",test,n,wind,draws,nv*35,n*18)
            frames,issues,metrics = [],[],[]
            times = [[],[],[],[]]
            for pose in ((0,7) if wind else (0,)):
                refs = []
                for v in range(4):
                    expect("begin",len(frames),v)
                    data = raw.read(FRAME.size)
                    require(len(data)==FRAME.size,f"Short frame {images}")
                    words = FRAME.unpack(data)
                    if v<2:
                        refs.append(words)
                    result = compare(words,refs[0],refs[v%2])
                    expect("image",images,pose,v,*result)
                    area,delta,mask,swap,peak,_ = result
                    if not area or mask or swap or peak>1 or delta*100>area:
                        issues.append(f"{pose}/{PATHS[v]}: area {area}, diff {delta}, mask {mask}, swap {swap}, peak {peak}")
                    metrics.append(result)
                    frames.append(data)
                    images += 1
            if test>=3:
                for block,v in enumerate(ORDER,len(frames)):
                    expect("begin",block,v)
                    for i in range(10):
                        row = next(rows,[])
                        require(len(row)==6 and row[:2]==["time",str(i)],f"Bad sample {row}")
                        value = tuple(map(float,row[2:]))
                        require(all(math.isfinite(x) and x>=0 for x in value)
                                and 0<value[0]<=1 and value[3]>0,f"Invalid timing {row}")
                        times[v].append(value)
                        samples += 1
            expect("review" if issues else "pass",test)
            reviews += bool(issues)
            if wind and frames[0]==frames[4]:
                issues.append("identical animation poses")
            results.append((frames,times,issues,metrics,nv*35,n*18))
        if not partial:
            require(not raw.read(1),"Trailing frame data")
            expect("end","complete",len(results),images,samples,reviews)
    require(next(rows,None) is None,"Trailing events")
    return memory,results,images,samples


def stats(series):
    cmd,cpu,queue,elapsed = zip(*series)
    return [max(cmd)*100,median(cpu),median(queue),sorted(queue)[18],
            median(elapsed),sorted(elapsed)[18],median(elapsed[:10]),median(elapsed[10:])]


def render(path,partial=False):
    memory,results,images,samples = read(path,partial)
    prefix = "partial-" if partial else ""
    issues = sum(bool(r[2]) for r in results)
    title = f"{prefix}Lab 6: {len(results)} tests, {images} images, {samples} samples, {issues} for review"
    page = ['<!doctype html><meta charset="utf-8"><title>OpenSK Lab 6</title>',
            '<style>body{font:15px system-ui;background:#122233;color:white;margin:2em}'
            'td,th{padding:.5em;border:1px solid #456}table{border-collapse:collapse}'
            'th{position:sticky;top:0;background:#234}</style>', '<h1>'+title+'</h1>',
            f'<p>Linear allocation deltas in bytes: textures {memory[0]}, VS {memory[1]}, GS {memory[2]}. '
            f'Command buffer capacity: {memory[3]}.</p>',
            '<p>Elapsed p50 / p95 in ms. Gold: pixel differences from VS. '
            'Review rows excluded from savings. Emulator times do not predict console speed.</p>',
            '<table><tr><th>Scene<th>VS<th>GS<th>VS swap<th>GS swap<th>Checks</tr>']
    with (path/(prefix+"results.csv")).open("w",newline="",encoding="utf-8") as f:
        out = csv.writer(f)
        fields = "cmd_pct cpu50 queue50 queue95 elapsed50 elapsed95 first50 second50".split()
        out.writerow(["test","count","wind","draws","issues","vs_bytes","gs_bytes","max_delta","max_mask","max_swap","peak"]+
                     [p+"_"+c for p in PATHS for c in fields]+["gs_saving_pct","vs_swap_ms","gs_swap_ms"])
        for t,(frames,times,problems,metrics,vb,gb) in enumerate(results):
            n,wind,d = PLAN[t]
            rows = [stats(s) for s in times] if times[0] else []
            comparison = [""]*3
            if rows and not problems:
                vs,gs,vs2,gs2 = (r[4] for r in rows)
                comparison = [round(100*(1-gs/vs),3),vs2-vs,gs2-gs]
            note = "; ".join(problems)
            out.writerow([t,n,wind,d,note,vb,gb,*[max(m[i] for m in metrics) for i in range(1,5)]]+
                         ([x for r in rows for x in r] if rows else [""]*32)+comparison)
            label = f"Type {(1,2,17)[t]}" if t<3 else "wind + camera" if wind else "static"
            page.append(f"<tr><td>{t+1}. {label}<br>{n} plants, {d} draws<br>{vb} / {gb} bytes")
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
