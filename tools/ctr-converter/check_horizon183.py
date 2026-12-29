"""Compare HZ94 atlases made from the same game with the same compiler."""
import mmap
from pathlib import Path
import struct
import sys

import numpy as np


def check(before, after):
    with Path(before).open("rb") as a, Path(after).open("rb") as b, \
            mmap.mmap(a.fileno(), 0, access=mmap.ACCESS_READ) as old, \
            mmap.mmap(b.fileno(), 0, access=mmap.ACCESS_READ) as new:
        assert len(old) == len(new)
        end = 12 + 17 * 14 * 20
        assert old[:end] == new[:end]
        magic, models, refs = struct.unpack_from("<3I", new)
        assert magic == 0x34395A48 and models and refs
        pages = changed = visible = previous = 0
        for offset, count, objects, tile, rows in struct.iter_unpack("<5I", new[12:end]):
            if not offset:
                continue
            assert offset == end and 8 <= tile <= 64 and rows <= 1024 and rows % 8 == 0
            start = offset + count * 25 * 8
            stop = start + rows * 2048
            end = stop + objects * 36
            assert old[offset:start] == new[offset:start], (pages, "view bounds")
            assert old[stop:end] == new[stop:end], (pages, "placements")
            x = np.frombuffer(old[start:stop], "<u2")
            y = np.frombuffer(new[start:stop], "<u2")
            previous += np.count_nonzero((x & 15) >= 6)
            visible += np.count_nonzero((y & 15) >= 6)
            changed += np.count_nonzero((x != y) & ((y & 15) >= 6))
            pages += 1
        assert end == len(old) and changed
        print(f"{models} models, {refs} placements, {pages} pages, {end} bytes")
        print(f"Visible texels: {previous} -> {visible}, changed: {changed}")


if __name__ == "__main__":
    check(*sys.argv[1:])
