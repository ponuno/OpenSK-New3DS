"""Optional CTR sidecar from OSPS and the final PICA maps. Standard library only."""
import argparse
from collections import Counter
from pathlib import Path
import struct
import tempfile


PROFILES = {"Performance": 32, "Balanced": 64, "Quality": 128}
STAGE_FORMAT = 1
SPREAD = (0, 1, 4, 5, 16, 17, 20, 21)


def checksum(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xffffffff
    return h


def effect_key(name):
    h = 0xcbf29ce484222325
    for b in ("textures/effects/"+name+".dds").encode("ascii"):
        h = ((h ^ b) * 0x100000001b3) & 0x7fffffffffffffff
    return h


# The LE torch, its permanent/removable variants and their addon emitters
# share these maps. Emitter frequency alone underweights handheld effects.
TORCH = {effect_key(n) for n in ("fxfireatlas04", "glowsoft01", "torchembers01")}


def particles(path):
    pak = path.read_bytes()
    p = memoryview(pak)[64:]
    if (pak[:12] != struct.pack("<4sHHI", b"OSKP", 1, 64, 1)
            or len(p) < 64 or p[:6] != b"OSPS\x01\x00"):
        raise ValueError("Expected single-entry OSPS v1")
    ne, eo, nm, mo = struct.unpack_from("<4I", p, 24)
    if not (64 <= eo <= eo + ne*464 <= mo <= mo + nm*112 <= len(p)):
        raise ValueError("Invalid OSPS ranges")
    mats = [struct.unpack_from("<Q24xQI", p, mo+i*112) for i in range(nm)]
    uses, palettes = Counter(), Counter()
    for i in range(ne):
        flags, mi = struct.unpack_from("<HH", p, eo+i*464+68)
        if mi >= nm:
            raise ValueError("Invalid emitter material")
        key, pal, mf = mats[mi]
        if key and not flags & (1 << 9):  # strip UVs can wrap arbitrarily
            uses[key] += 1
        if pal and mf & (3 << 21):
            palettes[pal] += 1
    return uses, palettes


def offset(x, y, w):
    return ((y//8)*(w//8)+x//8)*64 + SPREAD[x % 8] + 2*SPREAD[y % 8]


def ramp(src, w, h, rgb):
    # Store integer sums; dyn_pal_get's exact float rounding is done on load.
    out = bytearray()
    for row in range(33):
        r = g = b = 0
        for i in range(16):
            v = src[offset(i*(w-1)//15, row*(h-1)//32, w)]
            if rgb:
                r += (v >> 11)*255//31
                g += ((v >> 5) & 63)*255//63
                b += (v & 31)*255//31
                a = 255
            else:
                r += (v >> 12)*17
                g += ((v >> 8) & 15)*17
                b += ((v >> 4) & 15)*17
                a = (v & 15)*17
        out += struct.pack("<4H", r, g, b, a)
    return out


def tile(dst, side, x, y, src, w, h, tw, th):
    dx, dy = w//tw, h//th
    n = dx*dy
    for j in range(th):
        for i in range(tw):
            if n == 1:
                dst[offset(x+i, y+j, side)] = src[offset(i, j, w)]
                continue
            values = [src[offset(i*dx+u, j*dy+v, w)] for v in range(dy) for u in range(dx)]
            dst[offset(x+i, y+j, side)] = sum(
                ((sum((p >> s) & 15 for p in values)+n//2)//n) << s for s in (0, 4, 8, 12))
    # GPU_REPEAT bilinear neighbours, including corners. No mip levels.
    for j in range(-1, th+1):
        for i in (range(-1, tw+1) if j in (-1, th) else (-1, tw)):
            dst[offset(x+i, y+j, side)] = dst[offset(x+i % tw, y+j % th, side)]


def bake(root, output, profile, ps=None):
    cap = PROFILES[profile]
    side = cap*8
    uses, palettes = particles(ps or root/"particles.osk")
    idx = (root/"maps58.idx").read_bytes()
    count, = struct.unpack_from("<I", idx)
    if not 0 < count <= 8192 or len(idx) != 4+20*count:
        raise ValueError("Invalid maps58.idx")
    maps = {}
    for mid, (k, off, w, h, rgb) in enumerate(struct.iter_unpack("<QIHHI", idx[4:]), 1):
        if (not k or k in maps or rgb > 1 or off < 24 or
                any(d < 8 or d > 128 or d & (d-1) for d in (w, h))):
            raise ValueError("Invalid map record")
        maps[k] = mid, off, w, h, rgb
    pixels = bytearray(2*side*side)
    skyline = [0]*side
    rects, ramps = bytearray(), bytearray()
    covered = pal_hits = 0
    with (root/"maps58.bin").open("rb") as f:
        def source(k):
            _, off, w, h, rgb = maps[k]
            f.seek(off-20)
            if f.read(20) != struct.pack("<QIII", k, w, h, rgb):
                raise ValueError("maps58.bin/index mismatch")
            return struct.unpack("<%dH" % (w*h), f.read(2*w*h))

        for key in sorted(uses, key=lambda k: (k not in TORCH, -uses[k])):
            if key not in maps or maps[key][4]:
                continue
            mid, _, w, h, _ = maps[key]
            tw, th = min(w, cap), min(h, cap)
            y, x = min((max(skyline[i:i+tw+2]), i) for i in range(side-tw-1))
            if y+th+2 > side:
                continue
            skyline[x:x+tw+2] = [y+th+2]*(tw+2)
            tile(memoryview(pixels).cast("H"), side, x+1, y+1, source(key), w, h, tw, th)
            rects += struct.pack("<5H", mid, x+1, y+1, tw, th)
            covered += uses[key]
        for key, hits in palettes.most_common(128):
            if key in maps:
                mid, _, w, h, rgb = maps[key]
                ramps += struct.pack("<H", mid) + ramp(source(key), w, h, rgb)
                pal_hits += hits
    nr, np = len(rects)//10, len(ramps)//266
    if not nr:
        raise ValueError("No compatible particle textures")
    body = rects + ramps + pixels
    header = struct.pack("<4s5I", b"FX95", STAGE_FORMAT, side, nr, np, checksum(idx))
    output.parent.mkdir(parents=True, exist_ok=True)
    f = tempfile.NamedTemporaryFile(dir=output.parent, delete=False)
    tmp = Path(f.name)
    try:
        with f:
            f.write(header + struct.pack("<I", checksum(header+body)) + body)
        tmp.replace(output)
    finally:
        tmp.unlink(missing_ok=True)
    print(f"FX95 {profile}: {side}x{side}, {nr}/{len(uses)} maps, {covered}/{sum(uses.values())} "
          f"sprite emitters, {np} ramps ({pal_hits}/{sum(palettes.values())} references), "
          f"{output.stat().st_size} bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--particles", type=Path)
    parser.add_argument("--profile", choices=PROFILES, default="Balanced")
    parser.add_argument("--out", type=Path)
    args = parser.parse_args()
    bake(args.root, args.out or args.root/"fx95.bin", args.profile, args.particles)
