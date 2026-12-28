"""Verify Lab 2 images, input counts, ABBA order and queue samples."""
import argparse
import csv
import html
import math
from pathlib import Path
from statistics import median
import sys

from report import FRAME, image, require, stats

MODES = ("f2", "p2", "v2")
LABELS = {
    "area": ("full", "reuse"), "cache": ("shared", "unique"),
    "length": ("3", "extended"), "burst": ("full", "reuse"),
    "grass": ("indexed", "blade"), "switch": ("full", "reuse"),
}


def plan(profile, version="2.1"):
    require(profile in (*LABELS, "all", "check", "remaining"), "Unknown profile")
    for group in LABELS:
        if profile == "remaining":
            if group in ("area", "cache"):
                continue
        elif profile not in ("all", "check", group) or (profile == "check" and group == "switch"):
            continue
        if group in ("area", "cache"):
            for mode in MODES:
                if version == "2.1" and group == "cache" and mode == "v2":
                    continue
                for pairs in (128, 2048):
                    sizes = (2,) if group == "cache" else (2, 8, 32) if pairs == 128 else (2, 8)
                    for size in sizes:
                        yield group, mode, mode, size, pairs
        elif group == "length":
            for size in (5, 9):
                yield group, "v2", "v2", size, 2048
        elif group == "burst":
            for size in (1, 4, 16):
                yield group, f"burst{size}", f"burst{size}", size, 4096
        elif group == "grass":
            for pairs in (64, 256, 1024):
                yield group, "plain", "blade", 0, pairs
        else:
            for p in MODES:
                for q in MODES:
                    yield group, p, q, 64, 1


def index_count(case, variant):
    group, p, _, size, pairs = case
    if group == "burst":
        return pairs // size
    if group == "grass":
        return pairs if variant else 6*pairs
    if group == "length" and variant:
        return 2*pairs*(1+size)
    return pairs*(8 if p == "v2" else 6)


def valid_pixels(case, variant, data, covered, delta):
    group, _, _, size, _ = case
    if variant == 2:
        return 1900 <= delta <= 2200 and covered+delta == 4096
    if group == "burst":
        color = ((16 if size == 1 else size*8) << 16) | 255
        if not set(FRAME.unpack(data)) <= {0, color}:
            return False
        return 64 <= covered <= 192 if size == 1 else covered == 256
    if variant == 1:
        return True
    if group == "grass":
        return 500 <= covered <= 1800
    return covered == (4 if group == "length" else size*size)


def read(path, partial=False):
    lines = (path/"events.csv").read_text(encoding="ascii").splitlines()
    complete = bool(lines and lines[-1].startswith("end,complete,"))
    if partial:
        require(not complete, "This run is complete; omit --partial")
        # Exclude the last started test entirely, even if some samples survived.
        starts = [i for i,line in enumerate(lines) if line.startswith("test,")]
        require(len(starts) >= 2, "No preceding complete tests")
        print("INCOMPLETE, excluded:", lines[starts[-1]], "last record:", lines[-1])
        lines = lines[:starts[-1]]
    else:
        require(complete, f"Incomplete: {lines[-3:]}")
    rows = iter(csv.reader(lines))
    header = next(rows)
    require(len(header) == 8 and header[0] == "lab" and header[1] in ("2","2.1")
            and header[-2:] == ["3", "10"], "Bad header")
    profile = header[3]
    results = {}
    seq = samples = different = 0

    def expect(*parts):
        row = next(rows, [])
        require(row == list(map(str, parts)), f"Expected {parts}, got {row}")

    with (path/"frames.bin").open("rb") as raw:
        for number, case in enumerate(plan(profile,header[1])):
            if partial and number == len(starts)-1:
                break
            expect("test", number, *case)
            switch = case[0] == "switch"
            frames, issues, times = [], [], [[], []]
            for variant in range(3 if switch else 2):
                expect("begin", seq, variant)
                data = raw.read(FRAME.size)
                require(len(data) == FRAME.size, f"Short image {seq}")
                frames.append(data)
                covered, _, _, delta, checksum = stats(data, frames[0])
                expect("image", seq, covered, delta, checksum)
                if not valid_pixels(case, variant, data, covered, delta):
                    issues.append(f"invalid control {variant}")
                if variant == 1 and delta:
                    different += 1
                    issues.append(f"delta {delta} px")
                seq += 1
            if not switch and issues:
                expect("skip", number)
            elif not switch and profile != "check":
                for block, variant in enumerate((0, 1, 1, 0)):
                    expect("block", block, variant, index_count(case, variant))
                    for i in range(10):
                        row = next(rows, [])
                        require(len(row) == 5 and row[:2] == ["time", str(i)], f"Bad sample {case}/{i}")
                        sample = tuple(map(float, row[2:]))
                        require(all(math.isfinite(x) and x >= 0 for x in sample)
                                and 0 < sample[2] <= 1, f"Bad timing {sample}")
                        times[variant].append(sample)
                        samples += 1
            results[case] = frames, issues, times
        if not partial:
            require(not raw.read(1), "Extra frame data")
    if not partial:
        expect("end", "complete", len(results), seq, samples, different)
    require(next(rows, None) is None, "Trailing events")
    return header, results, seq, samples


def summary(values):
    cpu, queue, usage = zip(*values)
    return [median(cpu), sorted(cpu)[18], median(queue), sorted(queue)[18],
            median(queue[:10]), median(queue[10:]), max(usage)*100]


def render(path, baseline=None, partial=False):
    header, results, seq, samples = read(path,partial)
    prefix = "partial-" if partial else ""
    reference = {}
    if baseline:
        other, reference, _, _ = read(baseline)
        require(other[2] == header[2] and results.keys() <= reference.keys(), "Incompatible baseline")
        require(not any(v[1] for v in reference.values()), "Invalid baseline")
    page = ['<!doctype html><meta charset="utf-8"><title>OpenSK · Lab 2</title>',
            '<style>body{background:#121c27;color:#edf4fb;font:15px system-ui;margin:2em}'
            'table{border-collapse:collapse}img{width:88px;image-rendering:pixelated}'
            'td,th{padding:.5em;border:1px solid #405460}th{position:sticky;top:0;background:#234}'
            '.bad{color:#ffb25a}</style><h1>Primitive Engine · Lab 2</h1>',
            '<p>'+html.escape(" / ".join(header[2:5]))+'</p>',
            '<p>Queue p50 / p95 in ms. Positive savings favor B. Emulator timings do not predict console speed.'
            ' Gold = RGBA differences. Checkerboard = zero alpha. Baseline compares images only.</p>',
            '<table><tr><th>Group / programs / size / count<th>A<th>B<th>Negative<th>A vs B'
            '<th>Queue A<th>Queue B<th>Savings<th>Controls<th>Baseline Δ px</tr>']
    failed = changes = 0
    with (path/(prefix+"results.csv")).open("w", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        columns = "cpu50 cpu95 queue50 queue95 first50 second50 cmd_pct".split()
        writer.writerow("group source target size count A B delta_px issues baseline_delta_px".split() +
                        [v+"_"+name for v in "AB" for name in columns]+["saving_pct"])
        for case, (frames, issues, times) in results.items():
            a, b = frames[:2]
            labels = LABELS[case[0]]
            base = [stats(x,y)[3] for x,y in zip(frames, reference[case][0])] if reference else []
            changes += sum(d > 0 for d in base)
            failed += bool(issues)
            numbers, savings, desc = [], "", ["—", "—"]
            if times[0]:
                for i, series in enumerate(times):
                    values = summary(series)
                    numbers.extend(values)
                    desc[i] = f"{values[2]:.5f} / {values[3]:.5f}"
                if numbers[2]:
                    savings = round((1-numbers[9]/numbers[2])*100, 4)
            else:
                numbers = [""]*14
            note = "; ".join(issues)
            writer.writerow([*case, *labels, stats(a,b)[3], note, "/".join(map(str,base)), *numbers, savings])
            page.append(f'<tr><td>{" / ".join(map(str,case))}<td>{labels[0]}<br>{image(a)}'
                        f'<td>{labels[1]}<br>{image(b)}<td>{image(frames[2]) if len(frames)==3 else "—"}'
                        f'<td>{image(a,b)}<td>{desc[0]}<td>{desc[1]}<td>{str(savings)+"%" if savings!="" else "—"}'
                        f'<td class="{"bad" if issues else ""}">{note or "OK"}<td>{"/".join(map(str,base)) or "—"}</tr>')
    message = (f"{len(results)} tests, {seq} images, {samples} samples, {failed} anomalous cases, "
               f"{changes} changed baseline images")
    if partial:
        message = "INCOMPLETE — verified prefix only: "+message
    page.insert(2, "<h2>"+message+"</h2>")
    output = path/(prefix+"report.html")
    output.write_text("\n".join(page)+"</table>", encoding="utf-8")
    print(message, output)
    return 2 if failed or changes else 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--baseline", type=Path)
    parser.add_argument("--partial", action="store_true", help="Only verify tests before the interrupted one")
    args = parser.parse_args()
    try:
        sys.exit(render(args.run, args.baseline, args.partial))
    except (OSError, ValueError, csv.Error) as exc:
        sys.exit(f"INVALID: {exc}")
