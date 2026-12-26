"""Check both frozen-scene series and compare each one with its own baseline."""
import re
import sys
from pathlib import Path


RUNS = ("full", "no_skin", "no_static", "no_land", "no_particles", "no_texture",
        "no_horizon", "high_wide", "high", "low", "repeat")
TRIALS = ("full", "cull", "clip", "core2", "etc1", "all", "repeat")
ROW = re.compile(
    r"CTR107 (cart|crowd) (\w+) n (\d+) gpu ([\d.]+) p95 ([\d.]+) "
    r"cpu ([\d.]+) wait ([\d.]+) wall ([\d.]+) skin (\d+) static (\d+) land (\d+) sprites (\d+)")


def report(log, verbose=True):
    rows = ROW.findall(log)
    runs = TRIALS if "CTR109 cart " in log else RUNS
    expected = [(s, k) for s in ("cart", "crowd") for k in runs]
    if [(r[0], r[1]) for r in rows] != expected:
        raise ValueError(f"Expected ordered cart and crowd series, found {len(rows)} rows")
    results = {}
    for scene in ("cart", "crowd"):
        data = {r[1]: tuple(map(float, r[2:])) for r in rows if r[0] == scene}
        results[scene] = data
        start, end = data["full"][1], data["repeat"][1]
        base = (start + end) / 2
        if verbose:
            print(f"{scene}: full GPU {start:.2f} -> {end:.2f} ms, drift {end-start:+.2f} ms")
            print("mode            GPU    p95    CPU   wait   wall   GPU saved (ms)   skin batches LAND sprites")
        for key, (n, gpu, p95, cpu, wait, wall, skin, batches, land, sprites) in data.items():
            if n != 41 or p95 < gpu or wall <= 0 or gpu <= 0:
                raise ValueError(f"{scene}/{key}: invalid sample")
            for count, omit in ((skin, "no_skin"), (batches, "no_static"), (land, "no_land")):
                if (count == 0) != (key == omit):
                    raise ValueError(f"{scene}/{key}: inconsistent draw count for {omit}")
            if key == "no_particles" and sprites:
                raise ValueError(f"{scene}: particles still submitted")
            if verbose:
                print(f"{key:13} {gpu:6.2f} {p95:6.2f} {cpu:6.2f} {wait:6.2f} {wall:6.2f} "
                      f"{base-gpu:+9.2f}           {skin:4.0f} {batches:6.0f} {land:4.0f} {sprites:6.0f}")
        if abs(end-start) > max(1, base * .1):
            print("Warning: large baseline drift; repeat before interpreting small differences.")
        if base < 1:
            print("Sub-millisecond GPU timer: do not infer console performance from this run.")
    if runs == TRIALS:
        work = re.findall(r"CTR109 (\w+) (\w+) cull (\d+) etc (\d+) clip (\d+) removed (\d+) jobs (\d+) omitted (\d+)", log)
        if [r[:2] for r in work] != expected:
            raise ValueError("Missing optimization counters")
        for scene, key, *counters in work:
            cull, etc, clip, removed, jobs, omitted = map(int, counters)
            if (bool(cull) != (key in ("cull", "all")) or bool(etc) != (key in ("etc1", "all"))
                    or bool(clip or removed) != (key in ("clip", "all"))
                    or jobs != (41 if key in ("core2", "all") else 0)):
                raise ValueError(f"{scene}/{key}: inactive or unexpected path: {counters}")
            if omitted or results[scene][key][6:] != results[scene]["full"][6:]:
                raise ValueError(f"{scene}/{key}: incomplete or changed workload")
        if "CTR108 skin list full" in log:
            raise ValueError("Skin list overflow")
    if "CTR95 Gpu107 PASS" not in log or "CTR93 exit graphics released" not in log:
        raise ValueError("Missing completion or clean shutdown")
    return results


def compare(before, after):
    a, b = (report(log, verbose=False) for log in (before, after))
    for scene in a:
        poses = [re.search(rf"CTR107 begin {scene} stage (\d+) camera ([^\r\n]+)", log)
                 for log in (before, after)]
        if not all(poses) or poses[0].groups() != poses[1].groups():
            print(f"{scene}: different or missing stage/camera, skipping comparison")
            continue
        print(f"{scene}: median render CPU, ms (positive savings = faster)")
        for key in a[scene]:
            if key not in b[scene]:
                continue
            old, new = a[scene][key], b[scene][key]
            if old[6:] != new[6:]:
                print(f"{key:13} changed draw counts, skipping")
                continue
            print(f"{key:13} {old[3]:6.3f} -> {new[3]:6.3f}, saved {old[3]-new[3]:+.3f}")


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit("Usage: check_gpu107.py OpenSK-GPU107.txt [second-log.txt]")
    try:
        logs = [Path(p).read_text(encoding="utf-8", errors="replace") for p in sys.argv[1:]]
        if len(logs) == 1:
            report(logs[0])
        else:
            compare(*logs)
    except (OSError, ValueError) as error:
        sys.exit(str(error))
