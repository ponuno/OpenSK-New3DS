"""Compare timed, fully populated stretches of the CTR cart probe."""
import argparse
import re
from pathlib import Path


def sample(path):
    log = path.read_text(encoding="utf-8", errors="replace")
    if "exit graphics released" not in log or "empty 0 IO errors 0" not in log:
        raise ValueError(f"{path}: incomplete run")
    groups = re.findall(r"cart groups (\d+) omitted (\d+)", log)
    if len(groups) != 3 or len(set(groups)) != 1 or groups[0][1] != "0":
        raise ValueError(f"{path}: missing or inconsistent actor groups")
    rows = re.findall(
        r"\[\s*([\d.]+)\] I CTR96 cart (60|180|360) skins (\d+) verts (\d+) idx (\d+) "
        r"cumulative texture skips 0 capacity 0 culled 0", log)
    if [r[1] for r in rows] != ["60", "180", "360"] or len({r[2:] for r in rows}) != 1:
        raise ValueError(f"{path}: missing checkpoints or changed workload")
    wide = re.search(r"settings defaults wide (\d)", log)
    a, b, c = (float(r[0]) for r in rows)
    if not a < b < c:
        raise ValueError(f"{path}: non-increasing timestamps")
    return (wide[1] if wide else "?", groups[0][0], *rows[0][2:]), (b-a)/120, (c-b)/180


def audio(path):
    log = path.read_text(encoding="utf-8", errors="replace")
    points = re.findall(r"CTR96 mixer (play|end) grains (\d+) total_us (\d+) peak_us (\d+)", log)
    if len(points) < 2:
        return ""
    # Exclude startup and preload; compare the first gameplay sample to shutdown.
    _, first, start, _ = points[0]
    _, last, stop, peak = points[-1]
    blocks = int(last) - int(first)
    if blocks <= 0 or int(stop) < int(start):
        raise ValueError(f"{path}: invalid mixer counters")
    music = re.search(r"DSP music blocks (\d+) drained (\d+)([^\r\n]*)", log)
    queue = re.search(r"audio close writes (\d+) dropped (\d+) drained (\d+)", log)
    if not queue or queue.groups()[1:] != ("0", "0") or (music and music[2] != "0"):
        raise ValueError(f"{path}: audio queue failure")
    return (f"  mixer {(int(stop)-int(start))/blocks:.1f} us/block, peak {peak} us,"
            f" DSP music blocks {music[1] + music[3] if music else 0}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    workload, _, baseline = sample(args.logs[0])
    print("wide %s, groups %s, parts %s, vertices %s, indices %s" % workload)
    print("60-180   180-360   ms/frame and FPS gain for 180-360")
    for path in args.logs:
        key, early, late = sample(path)
        if key != workload:
            parser.error(f"{path}: workload {key} differs from baseline {workload}")
        print(f"{1/early:6.2f}   {1/late:7.2f}   {1000*late:5.2f} ms  {100*(baseline/late-1):+6.1f}%  {path}{audio(path)}")
