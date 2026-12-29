"""Compare maps110 streams made with the same maps58 index, before/after detail187."""
from collections import Counter
from pathlib import Path
import struct
import sys


def check(index, before, after, detail):
    idx, old, new = (Path(p).read_bytes() for p in (index, before, after))
    count, = struct.unpack_from("<I", idx)
    assert len(idx) == 4+20*count and len(old) == len(new)
    assert struct.unpack_from("<8sI", old) == (b"MAPS110A", count)
    end = 16+4*count
    assert old[:end] == new[:end], "format flags or file offsets changed"
    offsets = struct.unpack_from(f"<{count}I", old, 16)
    positions = [o & 0x7fffffff for o in offsets]+[len(old)]
    assert positions[0] == end
    eligible = {}
    with Path(detail).open("rb") as f:
        n, = struct.unpack("<I", f.read(4))
        for _ in range(n):
            key, w, h, rgb = struct.unpack("<QIII", f.read(20))
            assert rgb == 1 and key not in eligible
            pixels = f.read(w*h*2)
            assert len(pixels) == w*h*2
            eligible[key] = (w, h, pixels)
        assert not f.read(1)
    changes = Counter()
    for i, (key, _, w, h, rgb) in enumerate(struct.iter_unpack("<QIHHI", idx[4:])):
        a, b = positions[i:i+2]
        assert a < b
        if old[a:b] == new[a:b]:
            continue
        assert rgb == 1 and key in eligible and eligible[key][:2] == (w, h)
        if offsets[i] >> 31:
            assert b-a == sum((w*h//2) >> (2*j) for j in range(min(w,h).bit_length()-3))
            changes["ETC1"] += 1
        else:
            assert new[a:b] == eligible[key][2]
            changes["RGB565"] += 1
    assert changes
    print(count, "maps,", len(old), "bytes, changed:", dict(changes))


if __name__ == "__main__":
    check(*sys.argv[1:])
