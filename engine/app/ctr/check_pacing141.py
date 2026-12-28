"""Validate the timing counters in a CartDSP or hardware log."""
from pathlib import Path
import re
import sys
from statistics import mean


def check(path):
    log = Path(path).read_text(errors="replace")
    uncapped, poll = map(int, re.search(r"CTR139 unlocked ([01]) poll_us (100|500)", log).groups())
    rows = re.findall(r"CTR140 cap ([01]) fps ([\d.]+) pace ([\d.]+) requested ([\d.]+) slept (\d+) "
                      r"queue ([\d.]+) polls (\d+) pending (\d+) vb (\d+/\d+/\d+/\d+/\d+) over40 (\d+)", log)
    if not rows or "empty 0 IO errors 0" not in log or "CTR93 exit graphics released" not in log:
        raise ValueError(f"{path}: missing counters or incomplete run")
    for cap, fps, pace, requested, slept, queue, polls, pending, vb, slow in rows:
        if int(cap) == uncapped or (uncapped and (int(slept) or float(requested))):
            raise ValueError(f"{path}: limiter mismatch")
        if sum(map(int, vb.split("/"))) != 100 or max(map(int, (slept, pending, slow))) > 100:
            raise ValueError(f"{path}: invalid window")
        if float(fps) <= 0 or float(pace)+.002 < float(requested):
            raise ValueError(f"{path}: invalid duration")
    print(f"{path}: unlocked {uncapped}, poll {poll} us, {len(rows)*100} frames")
    for i, label in [(2, "pace ms"), (5, "queue ms"), (4, "slept %"), (9, "over40 %")]:
        print(f"  {label}: {mean(float(r[i]) for r in rows):.3f}")


if __name__ == "__main__":
    for filename in sys.argv[1:]:
        check(filename)
