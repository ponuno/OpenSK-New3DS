"""Audit an HZ94 export, including page halos and optional legacy coverage."""
import argparse
from collections import Counter
from math import isfinite
from pathlib import Path
import struct


def key(ref):
    # Ignore page-local model indices, padding and libm rounding differences.
    return tuple(round(x, 1) for x in ref[:3]) + (ref[-1],)


def audit(path, legacy):
    placements = Counter()
    pages = []
    with path.open("rb") as f:
        magic, models, count = struct.unpack("<3I", f.read(12))
        assert magic == 0x34395A48 and models and count
        directory = list(struct.iter_unpack("<5I", f.read(238 * 20)))
        for i, (offset, m, n, tile, rows) in enumerate(directory):
            page = Counter()
            pages.append(page)
            if not n:
                assert not any(directory[i])
                continue
            assert offset == f.tell() and 0 < m <= 512 and n <= 16384
            assert 8 <= tile <= 64 and 0 < rows <= 1024 and rows % 8 == 0
            crops = list(struct.iter_unpack("<HH4B", f.read(m * 200)))
            for x, y, l, t, w, h in crops:
                assert w >= 2 and h >= 2 and l+w <= tile and t+h <= tile
                assert x+w <= 1024 and y+h <= rows
            f.seek(rows * 2048, 1)
            seen = set()
            for ref in struct.iter_unpack("<6fII", f.read(n * 32)):
                assert all(map(isfinite, ref[:6])) and ref[3] > 0 and ref[7] <= 1
                assert -28 <= ref[0]//8192 < 32 and -20 <= ref[1]//8192 < 27
                seen.add(ref[6])
                page[ref[:6] + (ref[7],)] += 1
            assert seen == set(range(m))
            assert all(map(isfinite, struct.unpack(f"<{n}f", f.read(n * 4))))
            placements |= page
        assert f.tell() == path.stat().st_size
    assert sum(placements.values()) == count
    # Every camera page within range must contain the same multiplicity,
    # including duplicate authored placements. A halo is less than one page.
    positions = Counter()
    for ref, copies in placements.items():
        x, y = ref[:2]
        positions[key(ref)] += copies
        for j in range(int(y//32768)-1, int(y//32768)+2):
            for i in range(int(x//32768)-1, int(x//32768)+2):
                dx = max(0, abs(x-(i+.5)*32768)-16384)
                dy = max(0, abs(y-(j+.5)*32768)-16384)
                if dx*dx + dy*dy < 23047**2:
                    assert pages[(j+6)*17+i+8][ref] == copies
    print(f"{models} models, {count} refs, {sum(bool(p) for p in pages)} nonempty pages")
    print("Tile sizes:", Counter(p[3] for p in directory if p[2]))
    print("Peak refs:", max(p[2] for p in directory), "peak models:", max(p[1] for p in directory))
    for old in legacy:
        with old.open("rb") as f:
            magic, m, n = struct.unpack("<3I", f.read(12))
            size = {0x37325A48: 4096, 0x38325A48: 1024, 0x41325A48: 2048}[magic]
            f.seek((0 if size == 4096 else m * 200) + size * 1024, 1)
            previous = Counter(map(key, struct.iter_unpack("<6fII", f.read(n * 32))))
            assert sum(previous.values()) == n and not previous - positions
            print(f"{old.name}: retained {n}/{n} positions; added {count-n}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path)
    parser.add_argument("legacy", nargs="*", type=Path)
    args = parser.parse_args()
    audit(args.path, args.legacy)
