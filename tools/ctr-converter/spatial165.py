"""Optional offline CTR static draw optimization. Only touches converter work files."""
from collections import defaultdict
import hashlib
import mmap
from pathlib import Path
import struct

import numpy as np

from world95 import entries


def quality(xyz, tris):
    # Match the CTR 96-index groups, including the final short group.
    starts = np.arange(0, len(tris), 32)
    points = xyz[tris.reshape(-1)]
    extent = (np.maximum.reduceat(points, starts*3, axis=0) -
              np.minimum.reduceat(points, starts*3, axis=0))
    # Distinct indices per group bound the cost of rebuilding the clip boxes.
    ids = tris.astype(np.int64) + (np.arange(len(tris))[:, None]//32)*65536
    return extent.sum(), np.unique(ids).size


def spatial(xyz, tris):
    if len(tris) < 128:
        return False
    if int(tris.max()) >= len(xyz):
        raise ValueError("Invalid local triangle index")
    centers = xyz[tris].sum(axis=1)
    scale = np.maximum(np.ptp(centers, axis=0), 1e-12)
    q = ((centers-centers.min(axis=0))*(1023/scale)).astype(np.uint32)
    q = (q | (q << 16)) & 0x030000ff
    q = (q | (q << 8)) & 0x0300f00f
    q = (q | (q << 4)) & 0x030c30c3
    q = (q | (q << 2)) & 0x09249249
    code = q[:, 0] | (q[:, 1] << 1) | (q[:, 2] << 2)
    old, cost = quality(xyz, tris)
    if old <= 0:
        return False
    best = None
    bound = old*.90
    # Keep short vertex-cache runs intact. Move a partial tail only in
    # the per-triangle candidate, otherwise preserve its exact position.
    for step in (16, 8, 1):
        end = len(tris)//step*step
        by_block = code[:end].reshape(-1, step).mean(axis=1)
        candidate = tris.copy()
        candidate[:end] = tris[:end].reshape(-1, step, 3)[np.argsort(by_block, kind="stable")].reshape(-1, 3)
        new, work = quality(xyz, candidate)
        if new < bound and work <= cost*1.03:
            best, bound = candidate, new
    if best is None:
        return False
    tris[:] = best
    return True


def process(data, pos, size, textures, candidates, stats):
    if size < 112 or data[pos:pos+4] != b"OSKM":
        raise ValueError("Invalid mesh")
    ver, fmt, nv, ni, ns, nm, stride, flags = struct.unpack_from("<HHII4H", data, pos+4)
    if ver != 1 or fmt not in (1, 2) or flags & ~2:
        return
    so, mo, vo, io, lod = struct.unpack_from("<5I", data, pos+88)
    if stride != (20 if fmt == 1 else 24) or max(so+36*ns, mo+112*nm, vo+nv*stride, io+2*ni) > size:
        raise ValueError("Invalid mesh ranges")
    levels = 0
    if flags & 2:
        magic, levels, count = struct.unpack_from("<4sHH", data, pos+lod)
        if magic != b"OSKD" or levels > 2 or count != ns or lod+24+8*ns*levels > size:
            raise ValueError("Invalid mesh LODs")
    scale = np.array(struct.unpack_from("<3f", data, pos+64))
    blocked = set()
    usable = {}
    for i in range(ns):
        v, n, first, length, mat, subflags = struct.unpack_from("<4IHH", data, pos+so+i*36)
        if mat >= nm or v+n > nv or first+length > ni or length % 3:
            raise ValueError("Invalid submesh")
        base = pos+mo+112*mat
        key, bits, shader, cutoff = struct.unpack_from("<Q32xIBB", data, base)
        if (not n or subflags & ~8 or shader > 1 or
                bits & ((1 << 1) | (1 << 6) | (63 << 9) | (1 << 17) | (1 << 25))):
            blocked.add(base)
            continue
        start = pos+vo+v*stride
        if not bits & 1:
            ranges = [(first, length)]
            for level in range(levels):
                ranges.append(struct.unpack_from("<II", data, pos+lod+24+8*(ns*level+i)))
            for level, (begin, count) in enumerate(ranges):
                if count < 384:
                    continue
                # index_count covers only the base; LODs end before OSKD.
                if count % 3 or (level and (begin < ni or io+2*(begin+count) > lod)):
                    raise ValueError("Invalid LOD indices")
                xyz = np.ndarray((n, 3), "<i2", data, start, (stride, 2))*scale
                tris = np.ndarray((count//3, 3), "<u2", data, pos+io+2*begin)
                stats[0] += 1
                if spatial(xyz, tris):
                    stats[1] += 1
                    stats[2] += count//3
        if key not in textures or key == 0x409a293723ac9293:
            continue
        # A horizontal pair keeps V wrapping and orientation unchanged.
        # Leave four texels for the bilinear footprint even on low-memory paths.
        offset, _, factor = struct.unpack_from("<3f", data, base+48)
        u = np.ndarray(n, "<f2", data, start+12, (stride,)).astype(np.float32)*factor+offset
        width = textures[key][1]
        margin = (4-(64-width)//2)/width
        if not (u.min() >= margin and u.max() <= 1-margin):
            blocked.add(base)
        else:
            usable[base] = (key, cutoff if bits & 1 else -1)
    for base in usable.keys()-blocked:
        candidates[usable[base]].append(base)


def pair_pixels(raw, a, b):
    # Copy complete 8x8 PICA tiles, including wrapped padding for narrower maps.
    def half(record):
        off, width, height = record
        tiles = np.frombuffer(raw, "V128", width*height//64, off).reshape(height//8, width//8)
        return tiles[:, (np.arange(8)-(64-width)//16) % (width//8)]
    return np.concatenate((half(a), half(b)), axis=1).tobytes()


def bake(folder, echo=print):
    folder = Path(folder)
    idx = folder/"maps58.idx"
    pixels = folder/"maps58.bin"
    index = bytearray(idx.read_bytes())
    count, = struct.unpack_from("<I", index)
    if len(index) != 4+20*count or count > 9215:
        raise ValueError("Invalid texture index")
    records = list(struct.iter_unpack("<QIHHI", index[4:]))
    keys = {r[0] for r in records}
    textures = {k: (o,w,h) for k,o,w,h,rgb in records if not rgb and w in (16,32,64) and h in (32,64)}
    candidates = defaultdict(list)
    stats = [0, 0, 0]
    original = count
    changed = 0
    with (folder/"meshes.osk").open("r+b") as f, mmap.mmap(f.fileno(), 0) as data:
        for _, pos, size, kind in entries(data):
            if kind == 1:
                process(data, pos, size, textures, candidates, stats)
        buckets = defaultdict(list)
        for key, state in candidates:
            buckets[state, textures[key][2]].append(key)
        pairs = []
        for (state, height), items in buckets.items():
            items.sort(key=lambda k: (-len(candidates[k, state]), k))
            for a, b in zip(items[::2], items[1::2]):
                pairs.append((min(len(candidates[k,state]) for k in (a,b)), state, height, a, b))
        with pixels.open("r+b") as raw:
            source = raw.read()
            if struct.unpack_from("<I", source)[0] != count:
                raise ValueError("Mismatched texture count")
            raw.seek(0, 2)
            for _, state, height, a, b in sorted(pairs, reverse=True):
                # Match the one-based CTR map table.
                if count >= 9215:
                    break
                digest = hashlib.sha256(b"CTR165"+struct.pack("<QQ", a, b)).digest()
                key = int.from_bytes(digest[:8], "little") & ((1 << 63)-1)
                if not key or key in keys:
                    continue
                keys.add(key)
                raw.write(struct.pack("<QIII", key, 128, height, 0))
                index.extend(struct.pack("<QIHHI", key, raw.tell(), 128, height, 0))
                raw.write(pair_pixels(source, textures[a], textures[b]))
                count += 1
                for side, old in enumerate((a,b)):
                    width = textures[old][1]
                    for base in candidates[old,state]:
                        offset, _, factor = struct.unpack_from("<3f", data, base+48)
                        struct.pack_into("<Q", data, base, key)
                        struct.pack_into("<f", data, base+48, (offset*width+(64-width)//2+side*64)/128)
                        struct.pack_into("<f", data, base+56, factor*width/128)
                        changed += 1
            raw.seek(0)
            raw.write(struct.pack("<I", count))
    struct.pack_into("<I", index, 0, count)
    idx.write_bytes(index)
    echo(f"CTR165 reordered {stats[1]}/{stats[0]} ranges, {stats[2]} triangles; "
         f"{count-original} atlas pairs, {changed} materials")
