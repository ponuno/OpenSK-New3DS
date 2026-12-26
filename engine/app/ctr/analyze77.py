"""Inspect a CTR77 trace; wall-time partitions and nested timers are in us."""
import csv
import sys
from collections import Counter
from math import ceil
from pathlib import Path

MODES = ("native", "scaled", "interior", "transition")
PARTS = "outer app prof render post pace".split()
NESTED = "gpu_wait gpu_prev models submit io write lock sem sleep hud flush".split()


def load(path):
    with Path(path).open(newline="", encoding="ascii") as f:
        rows = [{k: int(v) for k, v in row.items()} for row in csv.DictReader(f)]
    if not rows:
        raise ValueError("empty trace")
    for i, r in enumerate(rows, rows[0]["frame"]):
        if r["frame"] != i or r["mode"] not in range(len(MODES)):
            raise ValueError(f"invalid frame or mode at {i}")
        if abs(r["total"] - sum(r[k] for k in PARTS)) > 10:
            raise ValueError(f"timing mismatch at {i}")
    return rows


def report(rows):
    for mode, name in enumerate(MODES):
        times = sorted(r["total"] for r in rows if r["mode"] == mode)
        if not times:
            continue
        quantiles = [times[ceil(len(times)*q)-1]/1000 for q in (.5, .95, .99, 1)]
        print(f"{name} n={len(times)} p50/p95/p99/max ms:",
              " ".join(f"{v:.2f}" for v in quantiles),
              ">40ms", sum(t > 40000 for t in times), ">60ms", sum(t > 60000 for t in times))
        if mode == 3:
            continue
        slow = [r for r in rows if r["mode"] == mode and r["total"] > 60000]
        if slow:
            dominant = Counter(max(PARTS, key=r.get) for r in slow)
            print("  largest phase >60ms:", dict(dominant))
            print("  overlapping events on slow frames:",
                  {key: sum(r[key] >= 10000 for r in slow)
                   for key in ("io","write","lock","sem","gpu_wait","submit","hud","flush")
                   if any(r[key] >= 10000 for r in slow)},
                  ">=10ms; oversleep >=5ms:", sum(r["pace"]-r["requested"] >= 5000 for r in slow),
                  "wraps:", sum(r["wraps"] for r in slow))
    # gpu_prev is the previous submission. Never add nested times to the wall time.
    drawn = [r for r in rows if r["mode"] != 3]
    for r in sorted(drawn, key=lambda x: -x["total"])[:5]:
        print(f"#{r['frame']} {MODES[r['mode']]} {r['total']/1000:.2f}ms",
              " ".join(f"{k}={r[k]/1000:.2f}" for k in PARTS + ["requested"] + NESTED if r[k]),
              " ".join(f"{k}={r[k]}" for k in ("reads","bytes","uploads","wraps") if r[k]))


if __name__ == "__main__":
    report(load(sys.argv[1]))
