"""Summarize sampled main-thread wall times between complete CTR140 markers."""
from pathlib import Path
import re
from statistics import median
import sys

from compare161 import load

APP = "init player env res world props physics draws lights grass actors items combat fx audio quest tail".split()
QUEST = "context update scenes starts ai scripts cells nearby scan packages vehicles triggers events".split()
ACTOR = "setup face behavior motion gaze lod separate animation finish".split()
INIT = "input blessings clocks marks stream".split()
RAG = "ragBodies ragSteps ragTime ragPose".split()


def samples(text):
    rows = {}
    for kind, frame, line in re.findall(r"CTR(174|144) frame (\d+) ([^\n]+)", text):
        if kind == "144" and not line.startswith("setup "):
            continue
        row = rows.setdefault(frame, {})
        for field, value in re.findall(r"(\w+) (\d+)", line):
            if kind == "144" and field == "draws":
                field = "actorDraws"
            if field in row:
                raise ValueError(f"duplicate {field} at {frame}")
            row[field] = int(value)
    if not rows:
        raise ValueError("no samples; enable 4")
    extra = INIT + RAG if any("input" in row for row in rows.values()) else []
    for frame, row in rows.items():
        missing = set(APP + QUEST + ACTOR + ["actorDraws"] + extra) - row.keys()
        if missing:
            raise ValueError(f"frame {frame}: missing {missing}")
        if extra and sum(row[k] for k in INIT) != row["init"]:
            raise ValueError(f"frame {frame}: incomplete init timing")
        row["total"] = sum(row[k] for k in APP)
        row["dialogueEtc"] = row["quest"] - row["context"] - row["update"]
        row["otherAI"] = row["ai"] - sum(row[k] for k in QUEST[6:])
        if min(row["dialogueEtc"], row["otherAI"]) < -2:
            raise ValueError(f"frame {frame}: inconsistent nested timings")
    return list(rows.values())


def report(path):
    mode, windows = load(path, True)
    blocks = re.split(r"CTR140 cap 0 fps [\d.]+ .* over40 \d+", path.read_text(errors="replace"))
    if len(blocks) != len(windows)+1 or len(windows) < 2:
        raise ValueError(f"{path}: unmatched windows")
    rows = samples("".join(blocks[1:-1]))
    print(path.parent.name, mode, len(rows), "warm samples, median/p95 us")

    def metric(key):
        values = sorted(row[key] for row in rows)
        return median(values), values[(95*len(values)-1)//100]

    groups = [["total"]+APP, ACTOR+["actorDraws"], QUEST[:2]+["dialogueEtc"],
              QUEST[2:6], QUEST[6:]+["otherAI"]]
    if "input" in rows[0]:
        groups.extend([INIT, RAG])
    for group in groups:
        print("  " + " ".join(f"{key} {m:g}/{p}" for key in sorted(group, key=metric, reverse=True)
                             for m, p in [metric(key)]))


if __name__ == "__main__":
    for root in sys.argv[1:]:
        paths = sorted(Path(root).glob("*/run.log"))
        if not paths:
            raise SystemExit(f"{root}: no route logs")
        for path in paths:
            report(path)
