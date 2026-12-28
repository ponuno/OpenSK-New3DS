"""Verify exact triangle membership and tile sampling, optionally on real converted data."""
import mmap
from pathlib import Path
import struct
import sys

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]/"scripts"))
from spatial165 import entries, pair_pixels, quality, spatial


def canonical(tris):
    return np.sort(tris.copy().view("V6").ravel())


def synthetic():
    rng = np.random.default_rng(165)
    xyz = rng.normal(size=(130*3, 3)) + np.repeat(np.arange(130) % 4, 3)[:, None]*100
    tris = np.arange(len(xyz), dtype="<u2").reshape(-1, 3)
    original = tris.copy()
    assert spatial(xyz, tris)
    assert np.array_equal(canonical(original), canonical(tris))
    assert quality(xyz, tris)[0] < quality(xyz, original)[0]*.9
    for w in (16, 32, 64):
        for h in (32, 64):
            raw = rng.bytes(4*w*h)
            atlas = pair_pixels(raw, (0,w,h), (2*w*h,w,h))
            for side in range(2):
                for y in range(h//8):
                    for x in range(8):
                        src = side*w*h*2 + (y*w//8 + (x-(64-w)//16) % (w//8))*128
                        dst = (y*16 + side*8+x)*128
                        assert atlas[dst:dst+128] == raw[src:src+128]
    print("PASS: triangle order within faces, partial tail and wrapped 8x8 tiles")


def check(before, after):
    index = (after/"maps58.idx").read_bytes()
    maps = {key: (o,w,h,r) for key,o,w,h,r in struct.iter_unpack("<QIHHI", index[4:])}
    assert len(maps) == struct.unpack_from("<I", index)[0] <= 9215
    raw = (after/"maps58.bin").read_bytes()
    stream = (after/"maps110.bin").read_bytes()
    magic, count = struct.unpack_from("<8sI", stream)
    assert magic == b"MAPS110A" and count == len(maps)
    table = dict(zip(maps, struct.unpack_from(f"<{count}I", stream, 16)))
    faces = mats = 0
    with before.open("rb") as f, (after/"meshes.osk").open("rb") as g, \
            mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as a, \
            mmap.mmap(g.fileno(), 0, access=mmap.ACCESS_READ) as b:
        assert len(a) == len(b)
        for _, pos, size, kind in entries(a):
            if a[pos:pos+size] == b[pos:pos+size]:
                continue
            assert kind == 1
            # Undo only verified edits; the remaining bytes must all match.
            orig = a[pos:pos+size]
            dst = bytearray(b[pos:pos+size])
            ns,nm,_,flags = struct.unpack_from("<4H", orig, 16)
            so,mo,vo,io,lod = struct.unpack_from("<5I", orig, 88)
            levels = struct.unpack_from("<H", orig, lod+4)[0] if flags & 2 else 0
            for i in range(ns):
                ranges = [struct.unpack_from("<II", orig, so+i*36+8)]
                ranges += [struct.unpack_from("<II", orig, lod+24+8*(ns*l+i)) for l in range(levels)]
                for first, length in ranges:
                    span = slice(io+first*2, io+(first+length)*2)
                    if orig[span] != dst[span]:
                        assert length >= 384
                        left,right = [np.frombuffer(p[span], "<u2").reshape(-1,3) for p in (orig,dst)]
                        assert np.array_equal(canonical(left), canonical(right))
                        dst[span] = orig[span]
                        faces += len(left)
            for j in range(nm):
                m = mo+j*112
                if orig[m:m+8] == dst[m:m+8]:
                    continue
                old,new = [struct.unpack_from("<Q", p, m)[0] for p in (orig,dst)]
                off,w,h,r = maps[old]
                start,width,height,rgb = maps[new]
                assert (width,height,rgb,r) == (128,h,0,0)
                u,_,factor = struct.unpack_from("<3f", orig, m+48)
                v,_,scaled = struct.unpack_from("<3f", dst, m+48)
                side = round((v*128-u*w-(64-w)//2)/64)
                assert side in (0,1) and scaled*128 == factor*w
                assert abs(v*128-u*w-(64-w)//2-side*64) < 1e-4
                for y in range(h//8):
                    src = off+y*w*16
                    target = start+(y*16+side*8+(64-w)//16)*128
                    assert raw[src:src+w*16] == raw[target:target+w*16]
                    # Packed ETC1A4 also has independent 8x8 tiles. Detect
                    # quality fallback changes and accidental block flips.
                    assert table[old] >> 31 == table[new] >> 31
                    rate = 1 if table[new] >> 31 else 2
                    x = (table[old] & 0x7fffffff)+y*w*8*rate
                    z = (table[new] & 0x7fffffff)+(target-start)//2*rate
                    assert stream[x:x+w*8*rate] == stream[z:z+w*8*rate]
                for at,n in ((0,8),(48,4),(56,4)):
                    dst[m+at:m+at+n] = orig[m+at:m+at+n]
                mats += 1
            assert dst == orig
    print(f"PASS: {faces} reordered triangles, {mats} atlas materials; all other mesh bytes unchanged")


if __name__ == "__main__":
    synthetic()
    if len(sys.argv) > 1:
        check(*map(Path, sys.argv[1:]))
