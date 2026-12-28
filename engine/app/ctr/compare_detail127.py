"""Compare cumulative CTR grass counts per rendered frame in two matching runs."""
from pathlib import Path
import re
import sys


def read(path):
    log = Path(path).read_text(errors="replace")
    mode = re.search(r"CTR127 decor ([01]) grass ([01])", log)
    if not mode:
        raise ValueError(f"{path}: missing CTR127 configuration")
    counter = re.compile(r"CTR127 (?:end )?rocks (\d+) cover (\d+) thin (\d+) parts (\d+) "
                         r"vertices (\d+) tris (\d+) duplicate vertices avoided (\d+)")
    frames = 0
    result = {}
    for line in log.splitlines():
        if match := re.search(r"CTR91 play frames (\d+)", line):
            frames = int(match[1])
        elif match := counter.search(line):
            if "CTR127 end" in line:
                total = re.search(r"CTR91 play end frames (\d+)", log)
                if not total:
                    continue
                frames = int(total[1])
            if frames:
                result[frames] = tuple(map(int, match.groups()))
    print(path, mode[0])
    return result


def compare(a, b):
    common = a.keys() & b.keys()
    if not common:
        raise ValueError("No matching frame counters")
    n = max(common)
    print(f"Through frame {n}")
    for i, label in enumerate(("rocks culled", "cover moved to near", "grass moved to near",
                               "parts", "vertices", "triangles", "duplicate vertices avoided")):
        if i in (1, 2):
            print(f"{label} (build total): {a[n][i]} -> {b[n][i]}")
        else:
            print(f"{label}/frame: {a[n][i]/n:.2f} -> {b[n][i]/n:.2f}")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("Usage: compare_detail127.py control.log candidate.log")
    compare(*(read(path) for path in sys.argv[1:]))
