"""Verify that only LAND ambient loss increased, including shared edges."""
import mmap
from pathlib import Path
import struct
import sys
import numpy as np


def check(source, result):
    with Path(source).open("rb") as f, Path(result).open("rb") as g, \
            mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as a, \
            mmap.mmap(g.fileno(), 0, access=mmap.ACCESS_READ) as b:
        assert len(a) == len(b)
        count, toc = struct.unpack_from("<I4xQ", a, 8)
        edges = {}
        histogram = np.zeros(256, dtype=np.int64)
        for p, in struct.iter_unpack("<8xQ16x", a[toc:toc+count*32]):
            if a[p:p+4] != b"OSKL":
                continue
            gx, gy = struct.unpack_from("<hh", a, p+12)
            for q in range(4):
                off, = struct.unpack_from("<I", a, p+96+56*q)
                old, new = (np.ndarray((17,17), "u1", data, p+off+11, (272,16)).astype(int)
                            for data in (a,b))
                assert (new >= old).all() and (new-old <= np.ceil(.88*(255-old))).all()
                histogram += np.bincount((new-old).ravel(), minlength=256)
                x, y = 2*gx+q%2, 2*gy+q//2
                for key, edge in [((x,y,0), new[0]), ((x,y+1,0), new[-1]),
                                  ((x,y,1), new[:,0]), ((x+1,y,1), new[:,-1])]:
                    assert edges.setdefault(key, edge.tobytes()) == edge.tobytes(), key
        step = 1 << 22
        changed = sum(np.count_nonzero(np.frombuffer(a[i:i+step],"u1") != np.frombuffer(b[i:i+step],"u1"))
                      for i in range(0, len(a), step))
        assert changed == histogram[1:].sum() and changed > 0
        print(f"{changed}/{histogram.sum()} vertices; {len(edges)} unique edges; "
              f"mean added loss {histogram @ np.arange(256)/changed:.2f}/255; {len(a)} bytes")


if __name__ == "__main__":
    check(*sys.argv[1:])
