"""Compare matched uncapped 100-tick windows, including the first block."""
from pathlib import Path
import re
import sys
from target158 import windows


def load(path, enabled):
    text = path.read_text(errors="replace")
    if not re.search(r"CTR91 play end frames \d+ elapsed \d+ ms empty 0 IO errors 0", text):
        raise ValueError(f"{path}: incomplete or failed")
    if not re.search(r"CTR91 audio end .*underruns 0 dropped 0 rejected \d+ errors 0", text):
        raise ValueError(f"{path}: audio failure")
    if re.search(r"CTR96 memory KiB .*failures [1-9]|CTR91 GPU timeout", text):
        raise ValueError(f"{path}: allocation or GPU failure")
    counters = re.search(r"CTR161 lists (\d+) cards (\d+) moved (\d+) early (\d+)", text)
    if not counters:
        raise ValueError(f"{path}: missing counters")
    lists, cards, moved, early = map(int, counters.groups())
    # The Dungeon route stays indoors and never constructs horizon cards.
    if path.parent.name.startswith("Dungeon-"):
        if not all(f"CTR117 arrival {cell} ready" in text for cell in ("0005de24", "000371de")):
            raise ValueError(f"{path}: incomplete dungeon route")
        enabled = False
    if not (lists <= cards <= lists*512 and moved <= cards and
            ((lists and early) if enabled else not (lists or early))):
        raise ValueError(f"{path}: unexpected pipeline counters")
    blocks = windows(text)
    if len(blocks) != 1:
        raise ValueError(f"{path}: need one stable mode")
    return next(iter(blocks.items()))


def compare(root, route, flag="c", other_root=None):
    mode, before = load(root/route/"run.log", "c" in route.split("-")[-1])
    other, after = load((other_root or root)/(route+flag)/"run.log", True)
    n = min(len(before), len(after))
    if mode != other or n < 2:
        raise ValueError("unmatched runs")
    def fps(rows, start):
        return (n-start)/sum(1/x[0] for x in rows[start:n])
    print(root.name, route, "->", (other_root or root).name, route+flag, mode, n*100, "ticks")
    for start in (0, 1):
        a, b = fps(before, start), fps(after, start)
        print(f"  skip {start}: {a:.2f} -> {b:.2f} FPS ({100*(b/a-1):+.1f}%), "
              f"saved {1000/a-1000/b:+.2f} ms/tick")


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("routes", nargs="+")
    parser.add_argument("--other", type=Path, help="compare another build with the same flags")
    parser.add_argument("--add", help="append these flags for the second run")
    args = parser.parse_args()
    for route in args.routes:
        flag = args.add
        if flag is None:
            flag = "" if args.other else ("H" if route.endswith("c") else "c")
        compare(args.root, route, flag, args.other)
