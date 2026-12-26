"""Compare HZ94 pages, including exact multiplicities, rotations and LAND anchors."""
from collections import Counter
from pathlib import Path
import struct
import sys

from check_lod import audit


def directory(f):
    assert f.read(4) == b"HZ94"
    f.seek(12)
    return list(struct.iter_unpack("<5I", f.read(238 * 20)))


def read_page(f, page):
    offset, models, count, _, rows = page
    f.seek(offset + models * 200 + rows * 2048)
    refs = struct.iter_unpack("<6fII", f.read(count * 32))
    heights = struct.unpack(f"<{count}f", f.read(count * 4))
    # Model numbers are page-local. Compare the entire placement except that index.
    return Counter(r[:6] + (r[7], z) for r, z in zip(refs, heights))


def visible_views(f, page):
    offset, models, count, _, rows = page
    if not count:
        return 0
    f.seek(offset)
    crops = list(struct.iter_unpack("<HH4B", f.read(models * 200)))
    atlas = f.read(rows * 2048)
    # RGBA4, Morton 8x8; GPU_GREATER 96 requires at least 6/15 alpha.
    spread = (0, 1, 4, 5, 16, 17, 20, 21)
    xs = [(x//8)*64 + spread[x % 8] for x in range(1024)]
    ys = [(y//8)*8192 + 2*spread[y % 8] for y in range(rows)]
    for x, y, _, _, w, h in crops:
        assert any((atlas[2*(a+b)] & 15) >= 6 for b in ys[y:y+h] for a in xs[x:x+w])
    for i in range(0, len(crops), 25):
        assert len(set(crops[i:i+25])) > 1, (offset, i)
    return len(crops)


def compare(new, old):
    with new.open("rb") as f, old.open("rb") as g:
        pages = directory(f)
        retained = views = 0
        for i, (page, base) in enumerate(zip(pages, directory(g))):
            views += visible_views(f, page)
            missing = read_page(g, base) - read_page(f, page)
            assert not missing, (i, missing.most_common(3))
            retained += base[2]
    peak = max(m * 200 + n * 36 + rows * 2048 for _, m, n, _, rows in pages)
    buffers = 4772 + max(p[1] for p in pages) * 200 + max(p[2] for p in pages) * 44
    print(f"{retained} previous / {sum(p[2] for p in pages)} current halo entries")
    print(f"{views} page views with visible texels")
    print(f"File {new.stat().st_size}, peak read {peak}, directory + buffers {buffers} bytes")


if __name__ == "__main__":
    current, previous, *legacy = map(Path, sys.argv[1:])
    audit(current, legacy)
    compare(current, previous)
