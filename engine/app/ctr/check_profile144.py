"""Check sampled CPU timings and group by MQ101 phase. Do not sum parallel work."""
from collections import defaultdict
from math import ceil
from pathlib import Path
import re
from statistics import median
import sys

COUNTS = "room batches active visible animated".split()
TIMERS = ("scan rank join select maps sort cache vertices packets flush static skinwait "
          "dynamic end queue setup face behavior motion gaze lod separate animation finish draws").split()


def samples(text):
    stage = 0
    frames = {}
    for line in text.splitlines():
        event = re.search(r"stage MQ101 (\d+)", line)
        if event:
            stage = int(event[1])
        entry = re.search(r"CTR144 frame (\d+) (.*)", line)
        if not entry:
            continue
        frame = int(entry[1])
        fields = {k:int(v) for k,v in re.findall(r"(\w+) (\d+)", entry[2])}
        row = frames.setdefault(frame, {"stage":stage})
        if not frame or frame % 7 or row.keys() & fields.keys():
            raise ValueError(f"duplicate or invalid sample {frame}")
        row.update(fields)
    if not frames:
        raise ValueError("no CTR144 frames")
    for frame, row in frames.items():
        missing = set(COUNTS + TIMERS) - row.keys()
        if missing or any(row[k] >= 2**31 for k in TIMERS):
            raise ValueError(f"incomplete or wrapped sample {frame}: {missing}")
    if not any(r["batches"] and r["scan"] and r["static"] for r in frames.values()):
        raise ValueError("no static workload measured")
    if any(r["active"] for r in frames.values()) and not any(r["animation"] for r in frames.values()):
        raise ValueError("missing animation timings")
    return frames.values()


def audio147(text):
    rows = []
    for line in text.splitlines():
        if "CTR147 core " not in line:
            continue
        r = {k:float(v) for k,v in re.findall(r"(\w+) (-?\d+(?:\.\d+)?)", line.split("CTR147 ")[1])}
        if set(r) != set("core blocks mix send sleep sleep_pct peak over immediate drains".split()):
            raise ValueError(f"incomplete mixer sample: {line}")
        total = r["mix"] + r["send"] + r["sleep"]
        if (r["blocks"] != 128 or total <= 0 or r["peak"] + .002 < r["mix"] + r["send"]
                or any(not 0 <= r[k] <= 128 for k in ("over","immediate","drains"))
                or abs(r["sleep_pct"] * total / 100 - r["sleep"]) > .002 + total * .000051):
            raise ValueError(f"inconsistent mixer sample: {line}")
        rows.append(r)
    if not rows:
        return
    print(f"Mixer: {len(rows)} windows, {128*len(rows)} reported blocks")
    for k in ("mix","send","sleep","sleep_pct"):
        print(f"{k:12} median {median(r[k] for r in rows):.3f}")
    print(f"max mix+send {max(r['peak'] for r in rows):.3f} ms",
          *(f"{k}={sum(int(r[k]) for r in rows)}" for k in ("over","immediate","drains")))


def geometry149(text):
    totals = re.search(r"CTR149 jobs (\d+) fences (\d+) wall ([\d.]+) blocked ([\d.]+) "
                       r"overlap ([\d.]+) join ([\d.]+)", text)
    if not totals:
        return
    jobs, fences = map(int, totals.groups()[:2])
    wall, blocked, overlap, wait = map(float, totals.groups()[2:])
    if fences > jobs or blocked + overlap > wall + .002:
        raise ValueError("invalid geometry timings")
    print(f"Geometry: {jobs} jobs, {fences} vertex fences, mean wall {wall:g} ms "
          f"including blocked {blocked:g}, overlap >= {overlap:g}, main join {wait:g} ms")
    split = re.search(r"CTR156 frames (\d+) assisted (\d+) main_vertices (\d+) "
                      r"worker_vertices (\d+) wall_us (\d+) main_us (\d+)", text)
    if split:
        frames, assisted, main, worker, elapsed, active = map(int, split.groups())
        if not (assisted <= frames <= jobs and bool(assisted) == bool(main)
                and bool(frames) == bool(main + worker)):
            raise ValueError("invalid shared vertex counts")
        if frames:
            print(f"Vertices: main assisted {assisted}/{frames} frames, "
                  f"{main}/{main+worker} vertices ({100*main/(main+worker):.1f}%), "
                  f"mean shared pass {elapsed/1000/frames:.3f} ms, "
                  f"main work {active/1000/max(1,assisted):.3f} ms per assisted frame")
    kicks = re.search(r"CTR91 GPU kicks (\d+) lead ([\d.]+) ms", text)
    if kicks and int(kicks[1]):
        print(f"GPU: {kicks[1]} early submissions, mean lead {kicks[2]} ms; "
              "Citro3D GPU timer excludes early work")


def report(path):
    text = Path(path).read_text(errors="replace")
    cache = re.search(r"CTR159 records hits (\d+) misses (\d+)", text)
    if cache:
        hits, misses = map(int, cache.groups())
        print(f"Quest records: {hits}/{hits+misses} hits ({100*hits/max(1,hits+misses):.1f}%)")
    sim = re.findall(r"CTR91 simulation game ([\d.]+) world ([\d.]+) actors ([\d.]+) "
                     r"quest ([\d.]+) combat ([\d.]+)", text)
    app = re.findall(r"CTR91 profile interior \d+ app ([\d.]+)", text)
    if sim and app:
        names = ("app", "game", "world", "actors", "quest", "combat")
        print("Simulation median ms:", " ".join(
            f"{k}={median(map(float, values)):.2f}"
            for k, values in zip(names, (app, *zip(*sim)))))
    io = re.search(r"CTR158 submitted (\d+) completed (\d+) hits (\d+) late (\d+) "
                   r"failed (\d+) evicted (\d+) sync (\d+) peak_us (\d+) "
                   r"background_ms ([\d.]+) foreground_ms ([\d.]+)", text)
    if "CTR158 reader 1 " in text and not io:
        raise ValueError("missing async texture shutdown counters")
    if io:
        submitted, done, hits, late, failed, evicted, sync, peak = map(int, io.groups()[:8])
        if not (0 <= submitted-done-failed <= 1 and hits+evicted <= done and
                late <= sync and peak <= float(io[10])*1000+6):
            raise ValueError("invalid texture staging totals")
        print(f"Textures: {hits}/{done} completed reads used, {late} late, {failed} failed, "
              f"{evicted} evicted, {sync} synchronous, peak {peak/1000:.2f} ms, "
              f"background {io[9]} ms, foreground {io[10]} ms")
    vis = re.search(r"CTR157 groups (\d+) indices (\d+) skipped (\d+) prefetched (\d+) "
                    r"used (\d+) bytes (\d+) load_us (\d+)", text)
    if vis:
        groups, indices, skipped, loaded, used, size, elapsed = map(int, vis.groups())
        if not (groups <= indices <= groups*96 and skipped <= indices-groups and
                used <= loaded and bool(loaded) == bool(size)):
            raise ValueError("invalid cluster or texture preload totals")
        print(f"Visibility: {groups} groups, skipped {skipped}/{indices} repeated indices "
              f"({100*skipped/max(1,indices):.1f}%), preload used {used}/{loaded} "
              f"textures, {size/1024:.1f} KiB in {elapsed/1000:.2f} ms")
    worker = re.search(r"CTR148 frames (\d+) worker (\d+) batches (\d+) wall ([\d.]+) wait ([\d.]+)", text)
    if "CTR148 incomplete queue" in text:
        raise ValueError("incomplete animation queue")
    if worker:
        frames, taken, total = map(int, worker.groups()[:3])
        rag = re.search(r"CTR175 rag frames (\d+) jobs (\d+)", text)
        rf, jobs = map(int, rag.groups()) if rag else (0, 0)
        if not (rf <= frames and 2*rf <= jobs <= 8*rf):
            raise ValueError("inconsistent ragdoll queue counters")
        if taken > total or not 3*(frames-rf) <= total-jobs <= 8*(frames-rf) or float(worker[5]) > float(worker[4]):
            raise ValueError("inconsistent animation queue counters")
        if frames:
            print(f"Animation: {frames} dispatches, worker {taken}/{total} batches "
                  f"({100*taken/total:.1f}%), mean wall {worker[4]} ms including wait {worker[5]} ms")
    elif re.search(r"CTR148 observed .* enabled 1", text):
        print("Animation worker started; no shutdown totals")
    audio147(text)
    geometry149(text)
    groups = defaultdict(list)
    for row in samples(text):
        stage = row["stage"]
        label = ("interior" if row["room"] else "exterior" if stage < 10 or stage >= 82
                 else "cart" if stage < 20 else "entry" if stage < 30
                 else "crowd" if stage < 40 else "execution" if stage < 70 else "attack")
        groups[label].append(row)
    for label, rows in groups.items():
        print(f"{label}: {len(rows)} samples, median/p95 ms")
        print(" ".join(f"{k}={median(r[k] for r in rows):g}" for k in COUNTS[1:]))
        for key in TIMERS:
            values = sorted(r[key]/1000 for r in rows)
            print(f"{key:12} {median(values):7.3f} {values[ceil(.95*len(values))-1]:7.3f}")


if __name__ == "__main__":
    report(sys.argv[1])
