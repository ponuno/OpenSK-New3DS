"""Verify a complete OpenSK-Lab run and build a standalone HTML report."""
import argparse
import base64
import csv
import html
import math
from pathlib import Path
import statistics
import struct
import sys
import zlib

SHADERS = ("fixed", "point", "variable")
CASES = ("single", "split", "reset", "list", "frame", "preset",
         "front", "back", "inv_front", "inv_back")
VARIANTS = ("full", "negative", "reuse")
FRAME = struct.Struct("<4096I")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def stats(data, ref):
    words = FRAME.unpack(data)
    crc = 2166136261
    for word in words:
        crc = ((crc ^ word) * 16777619) & 0xffffffff
    return (sum(w & 255 == 255 for w in words),
            sum(w >> 24 > 128 for w in words),
            sum((w >> 16) & 255 > 128 for w in words),
            sum(a != b for a, b in zip(words, FRAME.unpack(ref))), f"{crc:08x}")


def image(data, ref=None, size=64):
    """PNG with transparent pixels on a checkerboard, or a difference mask."""
    def chunk(tag, body):
        return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))

    buf = bytearray()
    for i, (w,) in enumerate(struct.iter_unpack("<I", data)):
        if i % size == 0:
            buf.append(0)
        if ref is not None:
            buf.extend((255, 180, 0) if w != struct.unpack_from("<I", ref, i*4)[0] else (0, 0, 0))
        elif w & 255:
            buf.extend((w >> 24, (w >> 16) & 255, (w >> 8) & 255))
        else:
            buf.extend([64 if (i // 8 ^ i // (size*8)) & 1 else 40] * 3)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(buf)) + chunk(b"IEND", b""))
    return f'<img alt="{size}x{size}" src="data:image/png;base64,' + base64.b64encode(png).decode() + '">'


def read_run(path):
    rows = (path / "events.csv").read_text(encoding="ascii").splitlines()
    require(rows and rows[-1].startswith("end,complete,"),
            f"{path}: incomplete or failed; last records: {rows[-3:]}")
    events = iter(csv.reader(rows))
    header = next(events)
    require(len(header) == 9 and header[:2] == ["lab", "1"], "Unsupported journal")
    _, _, build, profile, selection, repeats, model, date, automatic = header
    require(profile in ("controls", "matrix", "bench", "all") and selection in (*SHADERS, "all")
            and 1 <= int(repeats) <= 10 and automatic in ("0", "1"), "Bad run configuration")
    programs = SHADERS if selection == "all" else (selection,)
    variants = VARIANTS[:2] if profile == "controls" else VARIANTS
    cases = CASES[:1] if profile == "bench" else CASES
    frames, metrics, timing = {}, {}, {}
    errors = []
    def expect(*parts):
        actual = next(events, None)
        require(actual == list(map(str, parts)), f"Expected {parts}, got {actual}")

    with (path / "frames.bin").open("rb") as f:
        for shader in programs:
            for bits in (8, 16):
                for rep in range(int(repeats)):
                    for case in cases:
                        for variant in variants:
                            key = (shader, bits, case, variant, rep)
                            seq = len(frames)
                            expect("begin", seq, *key)
                            data = f.read(FRAME.size)
                            require(len(data) == FRAME.size, f"Short frame {seq}: {key}")
                            if variant == "full":
                                ref = data
                            values = stats(data, ref)
                            expect("image", seq, *values)
                            frames[key], metrics[key] = data, values
                            covered, red, green, delta, _ = values
                            if rep and data != frames[(*key[:-1], 0)]:
                                errors.append(f"{key}: unstable repeat")
                            if bits == 16 and data != frames[(shader, 8, case, variant, rep)]:
                                errors.append(f"{key}: index width changed pixels")
                            if variant == "reuse" and delta:
                                errors.append(f"{key}: reuse changed {delta} pixels")
                            if case in CASES[:6]:
                                if variant == "negative":
                                    require(1900 <= delta <= 2200 and covered+delta == 4096,
                                            f"{key}: broken negative control")
                                elif variant == "full":
                                    require(covered == 4096 and red+green >= 800, f"{key}: bad coverage")
                                    if (case == "preset" and red) or (case == "reset" and green):
                                        errors.append(f"{key}: b15 control differs")
                                    if case == "single" and min(red, green) < 400:
                                        errors.append(f"{key}: first/second invocation colors differ from prediction")
                            elif variant == "full":
                                require(1900 <= covered <= 2200, f"{key}: bad culled area")
                    if "front" in cases:
                        def get(case, variant="full"):
                            return frames[shader, bits, case, variant, rep]
                        for case, opposite in (("front", "inv_back"), ("back", "inv_front")):
                            if get(case) != get(opposite):
                                errors.append(f"{shader}/{bits}/{rep}: {case} != {opposite}")
                        if any(bool(a) == bool(b) for a,b in zip(get("front")[::4], get("back")[::4])):
                            errors.append(f"{shader}/{bits}/{rep}: culling masks not complementary")
                        for prefix in ("", "inv_"):
                            if sum(get(prefix+c) == get(prefix+c, "negative") for c in ("front", "back")) != 1:
                                errors.append(f"{shader}/{bits}/{rep}: culling negative control")
                if profile in ("bench", "all"):
                    for power in range(8):
                        for variant in ("full", "reuse"):
                            key = (shader, bits, variant, 2**power)
                            expect("batch", *key, 5, 30)
                            samples = []
                            for i in range(30):
                                row = next(events, [])
                                require(len(row) == 5 and row[:2] == ["time", str(i)], f"Bad timing {key}/{i}")
                                sample = tuple(map(float, row[2:]))
                                require(all(math.isfinite(x) and x >= 0 for x in sample)
                                        and sample[2] <= 1, f"Bad sample {sample}")
                                samples.append(sample)
                            cpu, gpu, usage = zip(*samples)
                            timing[key] = (statistics.median(cpu), sorted(cpu)[28],
                                           statistics.median(gpu), sorted(gpu)[28], max(usage)*100)
        require(not f.read(1), "Extra frame data")
    expect("end", "complete", len(frames), 0, sum(k[3]=="reuse" and v[3]>0 for k,v in metrics.items()))
    require(next(events, None) is None, "Trailing events")
    return header, frames, metrics, timing, errors


def render(path, baseline=None):
    header, frames, metrics, timing, errors = read_run(path)
    comparison = {}
    if baseline:
        other, comparison, _, _, issues = read_run(baseline)
        require(header[2:6] == other[2:6], "Baseline build, profile, shader or repeat count differs")
        require(not issues, "Baseline has discrepancies")
    source = path / "origin.txt"
    origin = source.read_text(encoding="utf-8") if source.exists() else "Unspecified device"
    page = ['<!doctype html><meta charset="utf-8"><title>OpenSK · PICA200</title>',
            '<style>body{font:15px system-ui;background:#101823;color:#ddeafa;margin:2em}'
            'table{border-collapse:collapse}td,th{padding:.45em;border:1px solid #405060}'
            'th{position:sticky;top:0;background:#20354a}img{image-rendering:pixelated;width:80px}'
            '.warn{color:#ffb854}pre{white-space:pre-wrap}</style>',
            '<h1>PICA200 · Primitive Engine</h1>', '<pre>'+html.escape(origin)+'</pre>',
            '<p>'+html.escape(" · ".join(header[2:6]))+' repeats · CFG model '+html.escape(header[6])+'</p>']
    if baseline:
        page.append("<p>Baseline: "+html.escape(str(baseline))+"</p>")
    page.append("<p>R/G: pixels above 128. Checkerboard: zero alpha. Gold: changed RGBA pixels. "
                "A zero negative delta under culling means that view cannot detect loss of triangle 2.</p>"
                "<table><tr><th>Mode / bits / case / repeat<th>Full<th>Negative<th>Reuse<th>Reuse Δ"
                "<th>Full R/G<th>Negative Δ<th>Reuse Δ px<th>Baseline Δ</tr>")
    with (path / "images.csv").open("w", newline="", encoding="utf-8") as f:
        out = csv.writer(f)
        out.writerow("shader bits case variant repeat covered red green delta checksum baseline_delta".split())
        changes = {}
        for key, data in frames.items():
            delta = stats(data, comparison[key])[3] if comparison else ""
            if delta:
                errors.append(f"{key}: {delta} pixels differ from baseline")
                changes.setdefault(key[:3]+key[4:], []).append(key[3]+image(data, comparison[key]))
            out.writerow((*key, *metrics[key], delta))
    for (shader, bits, case, variant, rep), data in frames.items():
        if variant != "full":
            continue
        key = shader, bits, case, rep
        def at(v):
            return shader, bits, case, v, rep
        reuse = frames.get(at("reuse"))
        _, r, g, _, _ = metrics[at("full")]
        page.append(f'<tr><td>{shader} / {bits} / {case} / {rep}<td>{image(data)}'
                    f'<td>{image(frames[at("negative")])}<td>{image(reuse) if reuse else "—"}'
                    f'<td>{image(reuse, data) if reuse else "—"}<td>{r}/{g}'
                    f'<td>{metrics[at("negative")][3]}<td>{metrics[at("reuse")][3] if reuse else "—"}'
                    f'<td>{" ".join(changes.get(key, [])) or ("0" if comparison else "—")}</tr>')
    page.append("</table>")
    if timing:
        page.append("<h2>Timing · ms</h2><p>Emulator times cannot establish hardware speed.</p>"
                    "<table><tr><th>Mode<th>Bits<th>Variant<th>Pairs<th>CPU p50<th>CPU p95"
                    "<th>Queue p50<th>Queue p95<th>Command buffer peak %</tr>")
        with (path / "timing.csv").open("w", newline="", encoding="utf-8") as f:
            out = csv.writer(f)
            out.writerow("shader bits variant pairs cpu_p50 cpu_p95 queue_p50 queue_p95 cmd_peak_pct".split())
            for key, values in timing.items():
                out.writerow((*key, *values))
                page.append("<tr>"+"".join(f"<td>{x}" for x in (*key, *(f"{v:.6f}" for v in values)))+"</tr>")
        page.append("</table>")
    summary = f"{len(frames)} images, {len(timing)*30} samples, {len(errors)} discrepancies"
    page.insert(3, f'<h2>{summary}</h2><pre class="warn">'+html.escape("\n".join(errors))+"</pre>")
    (path / "report.html").write_text("\n".join(page), encoding="utf-8")
    print(summary, path / "report.html")
    return 2 if errors else 0


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run", type=Path)
    parser.add_argument("--baseline", type=Path)
    args = parser.parse_args()
    try:
        sys.exit(render(args.run, args.baseline))
    except (OSError, ValueError, csv.Error) as exc:
        sys.exit(f"INVALID: {exc}")
