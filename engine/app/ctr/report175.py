"""Verify flag isolation and compare complete windows and sampled wall times."""
from pathlib import Path
import re
import sys
from statistics import median

from compare161 import compare
from report174 import samples


def inspect(folder):
    text = (folder/"run.log").read_text(errors="replace")
    flags = folder.name.split("-")[-1]
    stats = re.search(r"CTR175 rag frames (\d+) jobs (\d+) sun absent (\d+) fallback (\d+)", text)
    if not stats:
        raise ValueError(f"{folder}: missing CTR175")
    frames, jobs, absent, fallback = map(int, stats.groups())
    if not 2*frames <= jobs <= 8*frames or bool(frames) != ("d" in flags):
        raise ValueError(f"{folder}: unexpected ragdoll counters")
    if bool(absent+fallback) != ("v" in flags):
        raise ValueError(f"{folder}: unexpected effect counters")
    blocks = re.split(r"CTR140 cap 0 fps [\d.]+ .* over40 \d+", text)
    rows = samples("".join(blocks[1:-1]))
    print(folder.name, len(rows), "samples", stats.group(0))
    print("  medians us:", " ".join(f"{key} {median(row[key] for row in rows):g}"
          for key in ("total","blessings","animation","ragTime","ragPose")))


for arg in sys.argv[1:]:
    root = Path(arg)
    for folder in sorted(root.glob("*/run.log")):
        route = folder.parent.name
        inspect(folder.parent)
        if route.endswith("rs"):
            compare(root, route, "v")
            if route.startswith("Dungeon-"):
                compare(root, route+"v", "d")
                compare(root, route, "vd")
