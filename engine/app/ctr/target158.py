"""Azahar: base simulation FPS over equal 100-tick windows, without FG presents."""
from collections import defaultdict
from pathlib import Path
import re
import sys

TARGET = 50


def windows(text):
    rows = defaultdict(list)
    fg, screen = 0, "unknown"
    first, mixed = True, False
    for line in text.splitlines():
        scene = re.search(r"CTR106 scene (\d+x\d+) -> (\d+x\d+)", line)
        if scene:
            new = "/".join(scene.groups())
            mixed |= not first and new != screen
            screen = new
        if "CTR151 probe enabled" in line or "CTR93 setting fg " in line:
            mixed = True
        state = re.search(r"CTR151 window enabled ([01]) ", line)
        if state:
            new = int(state[1])
            mixed |= not first and new != fg
            fg = new
        frame = re.search(r"CTR140 cap (\d) fps ([\d.]+) .* over40 (\d+)", line)
        if not frame:
            continue
        if frame[1] == "0" and not mixed and float(frame[2]) > 0:
            rows[screen, fg].append((float(frame[2]), int(frame[3]), first))
        first, mixed = False, False
    return rows


def report(path):
    for (screen, fg), rows in windows(path.read_text(errors="replace")).items():
        # Equal frame counts => harmonic mean. Include slow gameplay and
        # streaming in the headline, show the first block separately too.
        n = len(rows)
        ms = sum(1000 / fps for fps, _, _ in rows) / n
        met = sum(fps >= TARGET for fps, _, _ in rows)
        warm = [fps for fps, _, first in rows if not first]
        after = f"{len(warm)/sum(1/x for x in warm):.2f}" if warm else "n/a"
        print(f"{path.parent.name} {screen} FG={fg}: {1000/ms:.2f} base FPS, "
              f"{ms:.2f} ms/tick, {ms-1000/TARGET:+.2f} ms vs budget, "
              f"{met}/{n} windows >= {TARGET}, >40 ms {sum(x[1] for x in rows)/n:.1f}%, "
              f"excluding first block {after} FPS")


if __name__ == "__main__":
    for arg in sys.argv[1:]:
        p = Path(arg)
        for log in sorted(p.glob("*/run.log")) if p.is_dir() else [p]:
            report(log)
