"""Summarise one OpenSK93.txt, including an interrupted hardware session."""
from pathlib import Path
import re
import statistics
import sys


def intro_profile(log):
    # MQ101 fires some lower numbered fragments after later milestones.
    # Keep samples in the current phase until the next milestone.
    phases = {10: "10-39", 40: "40-79", 80: "80-129", 130: "130-159"}
    samples = {name: {} for name in phases.values()}
    patterns = (
        (r"recent ([\d.]+) FPS interior 0", ("FPS",)),
        (r"CTR91 profile interior 0 app ([\d.]+) render ([\d.]+).* GPU ([\d.]+) ms", ("app", "render", "GPU")),
        (r"CTR93 dynamic ms prep [\d.]+ skin ([\d.]+)", ("skin",)),
        (r"CTR105 skin stage ([\d.]+) submit ([\d.]+) frame wait ([\d.]+)", ("stage", "submit", "wait")),
    )
    stage = 0
    for line in log.splitlines():
        event = re.search(r"(?:intro95: frame=\d+ stage=|stage MQ101 )(\d+)", line)
        if event:
            stage = max(stage, int(event[1]))
        if not 10 <= stage < 160:
            continue
        group = samples[phases[max(s for s in phases if s <= stage)]]
        for pattern, keys in patterns:
            match = re.search(pattern, line)
            if match:
                for key, value in zip(keys, match.groups()):
                    group.setdefault(key, []).append(float(value))
                break
    for name, data in samples.items():
        if data.get("FPS"):
            metrics = ", ".join(f"{key} {statistics.median(data[key]):.2f}"
                                for key in ("FPS", "app", "render", "GPU", "skin", "stage", "submit", "wait")
                                if key in data)
            print(f"MQ101 {name} ({len(data['FPS'])} FPS samples, median times in ms): {metrics}")


def report(path):
    log = Path(path).read_text(encoding="utf-8", errors="replace")
    samples = re.findall(r"CTR91 play frames (\d+) elapsed (\d+) ms free (\d+) KiB recent ([\d.]+) FPS interior ([01])", log)
    print(path)
    stages = re.findall(r"(?:intro95: frame=\d+ stage=|stage MQ101 )(-?\d+)", log)
    if stages:
        print("MQ101:", " -> ".join(s for i, s in enumerate(stages) if not i or s != stages[i-1]))
    if samples:
        print(f"Last sample: {samples[-1][0]} frames, {int(samples[-1][1])/60000:.1f} min; "
              f"minimum free linear memory {min(int(row[2]) for row in samples)} KiB")
        for flag, name in (("0", "outside"), ("1", "inside")):
            fps = [float(row[3]) for row in samples if row[4] == flag and float(row[3]) > 0]
            if fps:
                print(f"{name}: {len(fps)} samples, median {statistics.median(fps):.2f} FPS, min {min(fps):.2f}")
    else:
        print("No periodic gameplay samples")
    intro_profile(log)
    modes = re.findall(r"CTR106 scene (\d+x\d+ -> \d+x240)", log)
    if modes:
        print(f"Display: {len(modes)} reports, modes: {', '.join(dict.fromkeys(modes))}")
    for line in log.splitlines():
        if "CTR106 HOME GSP" in line or "CTR93 HOME " in line:
            print(line)
    memory = re.findall(r"CTR96 memory KiB cells (\d+)/(\d+) stalls (\d+) meta (\d+) frame peak (\d+) "
                        r"failures (\d+) heap used (\d+) bulk free (\d+) largest (\d+) failures (\d+)", log)
    if memory:
        used, reserved, stalls, meta, frame, refused, heap, free, largest, failed = zip(
            *(map(int, row) for row in memory))
        print(f"Sampled peaks (KiB): cells {max(used)}, reserved {max(reserved)}, meta {max(meta)}, "
              f"frame {max(frame)}, heap {max(heap)}; minimum bulk free {min(free)}, largest block {min(largest)}")
        print(f"Cell stalls {max(stalls)}, refused frame allocations {max(refused)}, allocation failures {max(failed)}")
    for metric in ("crowd peak", "output dropped", "general subtitles"):
        rows = [line for line in log.splitlines() if f"CTR96 {metric}" in line]
        if rows:
            print(rows[-1])
    for line in log.splitlines():
        if re.search(r"CTR93 menu (?:play|continue)|CTR93 continue slot|save: (?:loaded|CTR save dir)|"
                     r"CTR91 (?:play end|audio end|shutdown heap)|CTR96 texture cache|"
                     r"worker init failed|FAIL|IO errors [1-9]|\] E ", line):
            print(line)
    if "CTR93 exit graphics released" not in log:
        print("No clean graphics shutdown recorded. Last lines:")
        print("\n".join(log.splitlines()[-5:]))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit("Usage: soak96.py OpenSK93.txt [more logs...]")
    for name in sys.argv[1:]:
        report(name)
