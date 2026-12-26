"""Verify actor residency and sound playback from an instrumented Helgen replay."""
from pathlib import Path
import re
import sys


def check(path):
    log = path.read_text(encoding="utf-8")
    if "CTR95 Helgen PASS" not in log or "CTR93 exit graphics released" not in log:
        raise ValueError("Incomplete Helgen run")
    free = [int(x) for x in re.findall(r"play frames .*? free (\d+) KiB", log)]
    print("minimum sampled free linear KiB", min(free))
    for line in log.splitlines():
        if any(s in line for s in ("CTR109 child pending", "CTR111 ", "CTR110 uploads", "CTR91 audio end")):
            print(line)
    failures = []
    if re.search(r"crowd peak .*(?:omitted|texture skips|alloc failures) [1-9]", log):
        failures.append("crowd capacity or texture misses")
    if not re.search(r"audio end .*underruns 0 dropped 0 .*errors 0", log):
        failures.append("audio output")
    ready = set()
    snapshots = []
    for mesh, palette, resource in re.findall(r"child mesh (\d+) pal (\d+) skin \d+ resource (\d+)", log):
        if mesh == "0":
            ready = set()
        if palette == "1" and resource == "3":
            ready.add(mesh)
        if mesh == "3":
            snapshots.append(len(ready))
    parts = set(re.findall(r"child submitted sub (\d+) indices (\d+) tex (\d+)", log))
    print("Haming ready parts per snapshot", snapshots, "unique draw signatures", len(parts))
    if 4 not in snapshots or len(parts) < 4:
        failures.append("incomplete Haming")
    active = {}
    peaks = {"wing": [], "roar": [], "shout": []}
    for line in log.splitlines():
        start = re.search(r"CTR108 sound (\w+) voice (\d+) queued", line)
        if start:
            name, voice = start.groups()
            active[voice] = name
        end = re.search(r"CTR108 sound end (\d+) max gain ([\d.]+) PCM peak ([\d.]+)", line)
        if end:
            voice, gain, peak = end.groups()
            name = active.pop(voice, "").lower()
            for kind in peaks:
                if kind in name and float(gain) > 0 and float(peak) > 0:
                    peaks[kind].append(float(peak))
    for kind, samples in peaks.items():
        print(kind, len(samples), "non-silent, peak", max(samples, default=0))
        if len(samples) < (4 if kind == "shout" else 1):
            failures.append(kind)
    if failures:
        raise SystemExit(", ".join(failures))


if __name__ == "__main__":
    check(Path(sys.argv[1]))
