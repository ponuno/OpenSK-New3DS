"""Verify Lab 3 triplets and compare indexed, full GS and reuse GS."""
import argparse
import csv
import html
import math
from pathlib import Path
import struct
import sys

from report import image, require
from report2 import summary

SHAPES = {"grass": (16, 16), "canopy": (9, 10), "particles": (16, 16),
          "ribbon": (10, 10), "terrain": (9, 11)}
FRAME = struct.Struct("<16384I")
ORDER = (0, 1, 2, 2, 1, 0)


def plan(profile, version="3"):
    if version == "3.2" and profile in ("opaque", "cutout"):
        for kind in SHAPES:
            for count in (64, 512):
                yield kind, count, int(profile == "cutout")
        return
    require(profile in (*SHAPES, "check", "all"), "Unknown profile")
    if version == "3.2":
        yield from sorted(plan(profile), key=lambda case: case[2])
        return
    for kind in SHAPES:
        if profile in ("check", "all", kind):
            for count in (64, 512):
                for cut in (0, 1):
                    yield kind, count, cut


def read(path, partial=False):
    lines = (path/"events.csv").read_text(encoding="ascii").splitlines()
    complete = bool(lines and lines[-1].startswith("end,complete,"))
    if partial:
        starts = [i for i, line in enumerate(lines) if line.startswith("test,")]
        require(not complete and len(starts) >= 2, "Need an incomplete run with at least two started tests")
        print("Excluded:", lines[starts[-1]], "last record:", lines[-1])
        lines = lines[:starts[-1]]
    else:
        require(complete, f"Incomplete: {lines[-3:]}")
    rows = iter(csv.reader(lines))
    header = next(rows)
    require(len(header) == 7 and header[0] == "lab" and header[1] in ("3","3.1","3.2")
            and header[-1] in ("OSKG17", "synthetic"), "Bad header")
    results = {}
    seq = samples = skipped = 0

    def expect(*parts):
        row = next(rows, [])
        require(row == list(map(str, parts)), f"Expected {parts}, got {row}")

    with (path/"frames.bin").open("rb") as raw:
        for number, case in enumerate(plan(header[3], header[1])):
            if partial and number == len(starts)-1:
                break
            kind, count, cut = case
            expect("test", number, *case, *SHAPES[kind])
            frames, issues, times = [], [], [[], [], []]
            for v in range(3):
                expect("begin", seq, v)
                data = raw.read(FRAME.size)
                require(len(data) == FRAME.size, f"Short frame {seq}")
                frames.append(data)
                words = FRAME.unpack(data)
                checksum = 2166136261
                for w in words:
                    checksum = ((checksum ^ w)*16777619) & 0xffffffff
                covered = sum(bool(w & 255) for w in words)
                delta = sum(a != b for a,b in zip(words, FRAME.unpack(frames[0])))
                expect("image", seq, covered, delta, f"{checksum:08x}")
                if v == 0:
                    area = covered
                if covered < 64 or delta:
                    issues.append(f"variant {v}: {covered} covered, {delta} different")
                seq += 1
            if issues:
                expect("skip", number)
                skipped += 1
            elif header[3] != "check":
                for block, variant in enumerate(ORDER):
                    expect("block", block, variant)
                    for i in range(10):
                        row = next(rows, [])
                        require(len(row)==5 and row[:2]==["time", str(i)], f"Bad timing {case}/{i}")
                        value = tuple(map(float, row[2:]))
                        require(all(math.isfinite(x) and x >= 0 for x in value) and 0 < value[2] <= 1,
                                f"Invalid sample {value}")
                        times[variant].append(value)
                        samples += 1
            if cut and (kind,count,0) in results and area >= results[kind, count, 0][3]:
                issues.append("cutout did not reduce coverage")
            results[case] = frames, issues, times, area
        if not partial:
            require(not raw.read(1), "Extra frame data")
    if not partial:
        expect("end", "complete", len(results), seq, samples, skipped)
    require(next(rows, None) is None, "Trailing events")
    return header, results, seq, samples


def saving(a, b):
    return round(100*(1-b/a), 3) if a else ""


def render(path, partial=False):
    header, results, seq, samples = read(path, partial)
    prefix = "partial-" if partial else ""
    issues = sum(bool(r[1]) for r in results.values())
    title = ("Incomplete · " if partial else "") + f"{len(results)} tests, {seq} images, {samples} samples, {issues} anomalies"
    page = ['<!doctype html><meta charset="utf-8"><title>OpenSK · Lab 3</title>',
            '<style>body{background:#111b26;color:#eef6ff;font:15px system-ui;margin:2em}'
            'table{border-collapse:collapse}img{width:128px;image-rendering:pixelated}'
            'td,th{padding:.5em;border:1px solid #405460}th{position:sticky;top:0;background:#234}'
            '.bad{color:#ffb25a}</style><h1>Primitive Engine · Lab 3</h1>',
            '<p>'+html.escape(" / ".join(header[2:5]+header[-1:]))+'</p>', '<h2>'+title+'</h2>',
            '<p>Queue p50 / p95 in ms. Savings: reuse vs indexed, then reuse vs full GS. '
            'Checkerboard: zero alpha. Gold: changed RGBA pixels vs indexed. '
            'Emulator times do not predict console speed.</p>',
            '<table><tr><th>Shape / instances / material<th>Indexed<th>Full GS<th>Reuse GS'
            '<th>Savings<th>Controls</tr>']
    with (path/(prefix+"results.csv")).open("w", newline="", encoding="utf-8") as f:
        out = csv.writer(f)
        columns = "cpu50 cpu95 queue50 queue95 first50 second50 cmd_pct".split()
        out.writerow("shape instances cutout covered issues vertices emit_reuse indexed_bytes gs_bytes".split()+
                     [v+"_"+name for v in ("indexed","full","reuse") for name in columns]+
                     ["vs_indexed_pct", "vs_full_pct"])
        for (kind,count,cut), (frames, problems, times, area) in results.items():
            nv, emit = SHAPES[kind]
            note = "; ".join(problems)
            numbers, savings = [""]*21, ["", ""]
            cells = []
            if times[0] and not problems:
                numbers = [x for series in times for x in summary(series)]
                savings = [saving(numbers[i], numbers[16]) for i in (2,9)]
            for v, data in enumerate(frames):
                cell = image(data, size=128)
                if data != frames[0]:
                    cell += image(data, frames[0], size=128)
                if numbers[7*v+2] != "":
                    cell += f"<br>{numbers[7*v+2]:.5f} / {numbers[7*v+3]:.5f}"
                cells.append(cell)
            stride = 32 if header[1] == "3" else 16 if header[1]=="3.2" and not cut else 36
            out.writerow([kind,count,cut,area,note,nv,emit,(stride*nv+48)*count,18*count,*numbers,*savings])
            page.append(f'<tr><td>{kind} / {count} / {"cutout" if cut else "opaque"}<br>{area} pixels'
                        + "".join("<td>"+cell for cell in cells)
                        + '<td>'+"<br>".join(f"{p}%" if p!="" else "—" for p in savings)
                        + f'<td class="{"bad" if note else ""}">{note or "OK"}</tr>')
    output = path/(prefix+"report.html")
    output.write_text("\n".join(page)+"</table>", encoding="utf-8")
    print(title, header[-1], output)
    return 2 if issues else 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--partial", action="store_true")
    args = parser.parse_args()
    try:
        sys.exit(render(args.run, args.partial))
    except (OSError, ValueError, csv.Error) as exc:
        sys.exit(f"INVALID: {exc}")
