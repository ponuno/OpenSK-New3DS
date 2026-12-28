"""Verify Lab 4 against a pixel-by-pixel software oracle and compare three paths."""
import argparse
import csv
import html
import math
from pathlib import Path
from statistics import median
import struct
import sys

from report import image, require

PATHS = ("clip", "cpu", "gs")
ORDER = (1, 2, 0, 0, 1, 2, 2, 1, 0)
FRAME = struct.Struct("<16384I")


def plan(profile):
    if profile == "probe":
        return [(32, 2, 100), (32, 0, 100), (32, 0, 50), (32, 0, 0)]
    require(profile in ("check", "cull", "lod", "all"), "Unknown profile")
    levels = {"cull": (2, 8, 16), "lod": (0,)}.get(profile, (2, 8, 16, 0))
    return [(1000, level, pct) for level in levels for pct in (100, 75, 50, 25, 10, 0)]


def oracle(count, level, pct):
    mask = bytearray(FRAME.size)
    for i in range(count):
        rank = i if count == 32 else (37*i) % count
        if rank*100 >= count*pct:
            continue
        area = level or (2, 8, 16)[i % 3]
        x, y = 4*(i % 32), 127-4*(i//32)
        for j in range(area):
            pos = ((y-j//4)*128+x+j%4)*4
            mask[pos:pos+4] = b"\xff"*4
    return bytes(mask)


def read(path, partial=False):
    lines = (path/"events.csv").read_text(encoding="ascii").splitlines()
    complete = bool(lines and lines[-1].startswith("end,complete,"))
    require(complete != partial, "Use --partial only for an interrupted run")
    if partial:
        end = max((i for i, line in enumerate(lines) if line.startswith("pass,")), default=0)
        require(end, f"No completed test. Last events: {lines[-3:]}")
        lines = lines[:end+1]
    rows = iter(csv.reader(lines))
    header = next(rows, [])
    require(len(header)==6 and header[:2]==["lab","4"], "Bad header")
    cases = plan(header[3])
    if partial:
        cases = cases[:sum(line.startswith("pass,") for line in lines)]
    order = ORDER[:2] if header[3]=="probe" else ORDER[:3] if header[3]=="check" else ORDER
    results = []
    images = samples = 0

    def expect(*parts):
        row = next(rows, [])
        require(row==list(map(str, parts)), f"Expected {parts}, got {row}")

    with (path/"frames.bin").open("rb") as raw:
        for test, case in enumerate(cases):
            ref = oracle(*case)
            area = ref[::4].count(255)
            expect("test", test, *case, area)
            values = [[], [], []]
            for block, variant in enumerate(order):
                expect("begin", block, variant)
                if block < 3:
                    frame = raw.read(FRAME.size)
                    require(frame==ref, f"Frame {images} differs from software reference or is truncated")
                    checksum = 2166136261
                    for pixel in FRAME.unpack(frame):
                        checksum = ((checksum ^ pixel)*16777619) & 0xffffffff
                    expect("image", images, variant, area, 0, f"{checksum:08x}")
                    images += 1
                else:
                    for i in range(10):
                        row = next(rows, [])
                        require(len(row)==6 and row[:2]==["time",str(i)], f"Bad sample {row}")
                        value = tuple(map(float, row[2:]))
                        require(all(math.isfinite(x) and x>=0 for x in value)
                                and (variant==1 or value[0]==0) and value[3]>0, f"Invalid {row}")
                        values[variant].append(value)
                        samples += 1
            expect("pass", test)
            results.append((case, area, ref, values))
        if not partial:
            require(not raw.read(1), "Extra frame data")
            expect("end", "complete", len(results), images, samples)
    require(next(rows, None) is None, "Trailing events")
    return header, results, images, samples


def render(path, partial=False):
    header, results, images, samples = read(path, partial)
    prefix = "partial-" if partial else ""
    title = f"{prefix}{header[3]}: {len(results)} tests, {images} images, {samples} samples"
    page = ['<!doctype html><meta charset="utf-8"><title>OpenSK Lab 4</title>',
            '<style>body{font:16px system-ui;background:#122233;color:white;margin:2em}'
            'td,th{padding:.6em;border:1px solid #456}table{border-collapse:collapse}'
            'th{position:sticky;top:0;background:#234}</style>',
            '<h1>Point GS · '+title+'</h1>', html.escape(" / ".join(header[2:5])),
            '<p>All captured images match the software reference. Times in ms: queue p50 / p95, '
            'then elapsed p50 / p95. Elapsed includes CPU preparation and queue wait. '
            'Positive savings favor GS. Use console runs for timing.</p>',
            '<table><tr><th>LOD / visible<th>Verified frame<th>Clip<th>CPU filter<th>GS reject'
            '<th>Elapsed savings<br>vs clip / CPU</tr>']
    with (path/(prefix+"results.csv")).open("w", newline="", encoding="utf-8") as f:
        out = csv.writer(f)
        columns = ["prep50","cpu50","queue50","queue95","elapsed50","elapsed95","first50","second50"]
        out.writerow(["points","lod","visible_pct","pixels"]+
                     [p+"_"+c for p in PATHS for c in columns]+["vs_clip_pct","vs_cpu_pct"])
        for (count,level,pct), area, frame, values in results:
            cells = ["—"]*3
            stats = []
            savings = ["",""]
            if values[0]:
                for v, series in enumerate(values):
                    prep, cpu, queue, elapsed = zip(*series)
                    row = [median(prep),median(cpu),median(queue),sorted(queue)[18],
                           median(elapsed),sorted(elapsed)[18],median(elapsed[:10]),median(elapsed[10:])]
                    stats.extend(row)
                    cells[v] = f"{row[2]:.4f} / {row[3]:.4f}<br>{row[4]:.4f} / {row[5]:.4f}"
                savings = [round(100*(1-stats[20]/stats[j]),3) for j in (4,12)]
            out.writerow([count,level,pct,area,*(stats or [""]*24),*savings])
            page.append(f'<tr><td>{level or "mixed"} / {pct}%<br>{area} pixels<td>'+image(frame,size=128)
                        + "".join("<td>"+cell for cell in cells)+"<td>"
                        + " / ".join(f"{p}%" for p in savings if p!="")+"</tr>")
    output = path/(prefix+"report.html")
    output.write_text("\n".join(page)+"</table>", encoding="utf-8")
    print(title, "all frames verified", output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run",type=Path)
    parser.add_argument("--partial", action="store_true")
    args = parser.parse_args()
    try:
        render(args.run,args.partial)
    except (OSError,ValueError,csv.Error) as exc:
        sys.exit(f"INVALID: {exc}")
