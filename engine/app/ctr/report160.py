"""Compare reader placement with the requested CPU budget in a CTR log."""
from pathlib import Path
import re
import sys


def report(path):
    text = Path(path).read_text(errors="replace")
    mode = re.search(r"CTR160 mode ([012]) target (\d+) created (\d+) set (\w+) query (\w+) limit (-?\d+)", text)
    if not mode:
        raise ValueError(f"{path}: missing CTR160 mode")
    m, target, created, result, query, limit = mode.groups()
    expected = {"0": ("1", "25"), "1": ("1", "30"), "2": ("2", "0")}[m]
    verified = created == "1" and int(result, 16) == int(query, 16) == 0 and (target, limit) == expected
    print(f"{path}: mode {m}, target {target}, APT {limit}%")
    for name in ("osk_io", "textures"):
        if name == "textures" and "CTR158 reader 1 " not in text:
            continue
        observed = re.findall(rf"CTR160 {name} observed (-?\d+)", text)
        print(f"  {name}: {observed}")
        verified &= bool(observed) and all(core == target for core in observed)
    for phase in ("boot", "play", "end"):
        status = re.search(rf"CTR160 {phase} MHz (-?\d+) L2 (-?\d+) status (\w+)/(\w+)", text)
        if not status or int(status[3], 16) or int(status[4], 16) or status[1] == "-1" or status[2] == "-1":
            print(f"  {phase}: clock/L2 unavailable")
        else:
            print(f"  {phase}: {status[1]} MHz, L2 {status[2]}")
    print("  Reader placement and APT:", "match" if verified else "unconfirmed")


if __name__ == "__main__":
    for name in sys.argv[1:]:
        p = Path(name)
        for log in sorted(p.glob("*/run.log")) if p.is_dir() else [p]:
            report(log)
