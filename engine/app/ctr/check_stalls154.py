"""Summarize base frame deadlines and the worst sampled intervals in a CTR log."""
from pathlib import Path
import re
import sys


def report(path):
    log = Path(path).read_text(errors="replace")
    rows = [dict((k, int(v)) for k, v in re.findall(r"(\w+) (\d+)", line))
            for line in log.splitlines() if "CTR154 over33 " in line]
    if not rows:
        raise ValueError(f"{path}: no complete blocks with profiling enabled")
    for r in rows:
        if not (0 <= r["over50"] <= r["over33"] <= 100 and
                bool(r["over33"]) == (r["peak"] > 33333) and
                bool(r["over50"]) == (r["peak"] > 50000)):
            raise ValueError(f"inconsistent deadlines: {r}")
    print(f"{path}: {100*len(rows)} intervals, "
          f">33.33 ms {sum(r['over33'] for r in rows)/len(rows):.1f}%, "
          f">50 ms {sum(r['over50'] for r in rows)/len(rows):.1f}%")
    times = "peak outer app prepare render models queue join io compact".split()
    print("frame (ms) " + " ".join(times) + " built moved land")
    for r in sorted(rows, key=lambda row: row["peak"], reverse=True)[:5]:
        print(r["frame"], *(f"{r[k]/1000:.2f}" for k in times),
              r["built"], r["moved"], r["land"])
    details = [line for line in log.splitlines() if "CTR155 frame " in line]
    if details:
        if len(details) != len(rows):
            raise ValueError(f"{path}: missing render timing records")
        print("frame (ms) exterior terrain seams actors_fx output sd | window RAM SD terrain_ms/frame")
        for r, line in zip(rows, details):
            peak, window = line.split(" | window ")
            d, w = [dict((k, int(v)) for k, v in re.findall(r"(\w+) (\d+)", part))
                    for part in (peak, window)]
            if (r["frame"] != d["frame"] or d["sd_us"] > d["terrain"]
                    or d["ram"] > w["ram"] or d["reads"] > w["reads"]
                    or d["terrain"] > w["terrain_us"]):
                raise ValueError(f"inconsistent terrain counters: {line}")
            keys = "exterior terrain seams actors_fx output sd_us".split()
            print(d["frame"], *(f"{d[k]/1000:.2f}" for k in keys),
                  "|", w["ram"], w["reads"], f"{w['terrain_us']/100000:.2f}")


if __name__ == "__main__":
    for path in sys.argv[1:]:
        report(path)
