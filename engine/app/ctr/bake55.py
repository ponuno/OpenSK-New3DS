"""Bake build/ctr51/land55.bin: one 128x128 RGB565 PICA200-tiled texture per terrain quadrant,
blending every layer_key of the quadrant, so the CTR renderer binds one baked texture per
quadrant instead of a single layer.

Inputs:
- build/ctr45/world_tamriel.osk: raw scan for OSKL payloads (OskTerrainHeader, shared/include/
  osk/world.h; layout and weight semantics per tools/oskc/terrain_convert.cpp), cross-checked
  against the OSKP table of contents (shared/include/osk/pak.h).
- build/ctr51/maps51.bin (engine/app/ctr/maps.sh): u32 count, then per texture u64 osk_path_key,
  u32 width, u32 height, u32 isRGB565, width*height u16 PICA200 8x8-tiled texels.

Conventions:
- Quadrant q (0=SW, 1=SE, 2=NW, 3=NE) of cell (grid_x, grid_y) covers world
  [qx0, qx0+2048) x [qy0, qy0+2048), qx0 = grid_x*4096 + (q&1)*2048, qy0 = grid_y*4096 + (q>>1)*2048.
- Output row 0 is the NORTH edge, column 0 the west edge, so the shader can sample with
  UV (x/2048, 1+y/2048) and repeat (y = negated world y, as in ctr_river.inc). Texel (r, c)
  centre = (qx0 + (c+.5)*16, qy0 + 2048 - (r+.5)*16); 16 world units per texel.
- Layer textures are sampled at world UV (x/512, -y/512) with repeat, like tools/oskc/ctr_river.inc
  (bilinear here, matching the runtime's GPU_LINEAR filter; ctr_river.inc itself uses nearest).
- Weights: 289 u8[4] at quad.weight_offset, vertex v = ly*17 + lx (row-major), byte k = opacity of
  layer_keys[k+1]; base weight = 1 - sum of the four, NOT clamped (terrain_f.cg raw-sum model;
  this pak's weight sums reach 346/255). Blend: base*(1 - sum w) + sum layer_k * w_k, weights
  bilinear over the 17x17 vertex grid (vertex lx,ly sits at world offset lx*128, ly*128).
- Quantisation uses convert()'s sub-LSB Bayer-dithered rgb565 (tools/oskc/main_ctr.cpp).

Output (little-endian): u32 count, then per record s16 grid_x, s16 grid_y, u32 quadrant and
128*128*2 bytes of tiled RGB565. Records sorted by (grid_y, grid_x, quadrant).

Usage: python engine/app/ctr/bake55.py
"""
import re
import struct
from pathlib import Path

import numpy as np

root = Path(__file__).resolve().parents[3]
world_path = root / 'build' / 'ctr45' / 'world_tamriel.osk'
maps_path = root / 'build' / 'ctr51' / 'maps51.bin'
out_path = root / 'build' / 'ctr51' / 'land55.bin'

CELL = 4096             # world units per cell side (OSK_CELL_SIZE)
QUAD_SIDE = 2048        # world units per quadrant side
BAKE = 128              # baked texels per quadrant side
TEXEL = QUAD_SIDE // BAKE   # 16 world units per baked texel
GRID = 17               # vertices per quadrant side (OSK_TERRAIN_QUAD_VERTS)
VERT_STEP = 128         # world units between terrain vertices (33x33 LAND grid over 4096)
TILE_UNITS = 512        # layer textures repeat every 512 world units
SPREAD = np.array([0, 1, 4, 5, 16, 17, 20, 21])  # PICA200 Morton order inside an 8x8 tile
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], dtype=np.float64)


def tiled_index(w, h):
    """(h, w) int array: tiled offset of each row-major (y, x) texel (PICA200 8x8 tiles)."""
    y, x = np.mgrid[0:h, 0:w]
    return (y // 8 * (w // 8) + x // 8) * 64 + SPREAD[x % 8] + 2 * SPREAD[y % 8]


def scan_terrains(data):
    """Raw scan for OSKL payloads; validate each candidate against the world.h layout."""
    terrains = []
    for m in re.finditer(b'OSKL', data):
        off = m.start()
        if off + 296 > len(data):
            continue
        version, vfmt = struct.unpack_from('<HH', data, off + 4)
        world_id = struct.unpack_from('<I', data, off + 8)[0]
        gx, gy = struct.unpack_from('<hh', data, off + 12)
        pos_scale = struct.unpack_from('<3f', data, off + 24)
        pos_bias = struct.unpack_from('<3f', data, off + 36)
        index_off, index_count = struct.unpack_from('<II', data, off + 48)
        ok = version == 1 and vfmt == 4 and index_count == 16 * 16 * 6
        ok = ok and off + index_off + index_count * 2 <= len(data)
        quads = []
        for q in range(4):
            base = off + 56 + q * 56
            keys = struct.unpack_from('<5Q', data, base)
            voff, woff = struct.unpack_from('<II', data, base + 40)
            lcount, dropped = struct.unpack_from('<BB', data, base + 48)
            ok = ok and 1 <= lcount <= 5
            ok = ok and off + voff + GRID * GRID * 16 <= len(data)
            ok = ok and off + woff + GRID * GRID * 4 <= len(data)
            quads.append((keys, voff, woff, lcount, dropped))
        if not ok:
            print(f'warning: skipping invalid OSKL candidate at file offset {off}')
            continue
        terrains.append({'off': off, 'world_id': world_id, 'gx': gx, 'gy': gy,
                         'pos_scale': pos_scale, 'pos_bias': pos_bias, 'quads': quads})
    return terrains


def toc_terrain_offsets(data):
    """OSKP table of contents: sorted file offsets of OSK_ASSET_TERRAIN (type 4) payloads."""
    if data[:4] != b'OSKP':
        return None
    count = struct.unpack_from('<I', data, 8)[0]
    toc = struct.unpack_from('<Q', data, 16)[0]
    offs = []
    for i in range(count):
        entry = toc + i * 32
        if struct.unpack_from('<H', data, entry + 24)[0] == 4:
            offs.append(struct.unpack_from('<Q', data, entry + 8)[0])
    return sorted(offs)


def load_maps(path):
    """maps51.bin per maps.sh. Returns key -> (rgb float32 [h, w, 3] in 0..1, w, h), unswizzled."""
    data = path.read_bytes()
    count = struct.unpack_from('<I', data, 0)[0]
    off = 4
    maps = {}
    for _ in range(count):
        key, w, h, is565 = struct.unpack_from('<QIII', data, off)
        off += 20
        tiled = np.frombuffer(data, dtype='<u2', count=w * h, offset=off)
        off += w * h * 2
        px = tiled[tiled_index(w, h)].reshape(h, w)
        if is565:
            r, g, b = (px >> 11) & 31, (px >> 5) & 63, px & 31
            rgb = np.dstack([r / 31.0, g / 63.0, b / 31.0])
        else:
            r, g, b = (px >> 12) & 15, (px >> 8) & 15, (px >> 4) & 15
            rgb = np.dstack([r / 15.0, g / 15.0, b / 15.0])
        maps[key] = (rgb.astype(np.float32), w, h)
    assert off == len(data), f'{path}: {len(data) - off} trailing bytes'
    return maps


def sample_wrap(rgb, w, h, u, v):
    """Bilinear sample with repeat wrap; u, v broadcastable UV grids (world UV, any range)."""
    x = u * w - 0.5
    y = v * h - 0.5
    x0 = np.floor(x)
    y0 = np.floor(y)
    fx = (x - x0)[..., None]
    fy = (y - y0)[..., None]
    x0 = x0.astype(np.int64) % w
    y0 = y0.astype(np.int64) % h
    x1 = (x0 + 1) % w
    y1 = (y0 + 1) % h
    top = rgb[y0, x0] * (1 - fx) + rgb[y0, x1] * fx
    bot = rgb[y1, x0] * (1 - fx) + rgb[y1, x1] * fx
    return top * (1 - fy) + bot * fy


def bake_quadrant(data, terr, q, maps, missing):
    """One quadrant -> (BAKE*BAKE,) '<u2' tiled RGB565."""
    gx, gy = terr['gx'], terr['gy']
    keys, voff, woff, lcount, dropped = terr['quads'][q]
    off = terr['off']
    qx0 = gx * CELL + (q & 1) * QUAD_SIDE
    qy0 = gy * CELL + (q >> 1) * QUAD_SIDE

    # Texel centres: column c -> world x (west to east), row r -> world y (row 0 = north edge).
    c = np.arange(BAKE)
    r = np.arange(BAKE)
    wx = qx0 + (c + 0.5) * TEXEL
    wy = qy0 + QUAD_SIDE - (r + 0.5) * TEXEL

    # Bilinear weights over the 17x17 vertex grid; vertex lx,ly at world offset lx*128, ly*128.
    fx = (wx - qx0) / VERT_STEP
    fy = (wy - qy0) / VERT_STEP
    i0 = np.floor(fx).astype(np.int64)
    j0 = np.floor(fy).astype(np.int64)
    ax = (fx - i0)[None, :]
    ay = (fy - j0)[:, None]
    I0, J0 = i0[None, :], j0[:, None]
    W = np.frombuffer(data, dtype=np.uint8, count=GRID * GRID * 4, offset=off + woff)
    W = W.reshape(GRID, GRID, 4).astype(np.float64) / 255.0
    w = []
    for k in range(4):
        Wk = W[:, :, k]
        w.append((Wk[J0, I0] * (1 - ax) + Wk[J0, I0 + 1] * ax) * (1 - ay)
                 + (Wk[J0 + 1, I0] * (1 - ax) + Wk[J0 + 1, I0 + 1] * ax) * ay)
    w_base = 1.0 - w[0] - w[1] - w[2] - w[3]  # unclamped, terrain_f raw-sum model

    # Layer colours at world UV (x/512, -y/512), repeated.
    U = (wx / TILE_UNITS)[None, :]
    V = (-wy / TILE_UNITS)[:, None]
    cache = {}

    def layer_rgb(key):
        if key not in cache:
            if key == 0 or key not in maps:
                missing[key] = missing.get(key, 0) + 1
                cache[key] = np.ones((BAKE, BAKE, 3))  # white: the CTR runtime's fallback tex
            else:
                rgb, w, h = maps[key]
                cache[key] = sample_wrap(rgb, w, h, U, V)
        return cache[key]

    color = layer_rgb(keys[0]) * w_base[..., None]
    for k in range(4):
        if keys[k + 1] != 0:
            color = color + layer_rgb(keys[k + 1]) * w[k][..., None]

    # convert()'s sub-LSB Bayer dither, then RGB565.
    bias = 0.5 + (BAYER[np.ix_(r % 4, c % 4)] - 7.5) * 0.04

    def quant(channel, m):
        return np.floor(np.clip(channel, 0.0, 1.0) * m + bias).astype(np.uint16)

    px = (quant(color[..., 0], 31) << 11) | (quant(color[..., 1], 63) << 5) | quant(color[..., 2], 31)
    tiled = np.empty(BAKE * BAKE, dtype='<u2')
    tiled[tiled_index(BAKE, BAKE)] = px
    return tiled


def main():
    data = world_path.read_bytes()
    terrains = scan_terrains(data)
    toc = toc_terrain_offsets(data)
    scan_offs = sorted(t['off'] for t in terrains)
    print(f'{world_path.name}: {len(scan_offs)} valid OSKL headers scanned'
          + (f', pak TOC terrain offsets match: {toc == scan_offs}' if toc is not None else ''))

    cells = {}
    for t in terrains:
        key = (t['gx'], t['gy'])
        if key in cells:
            print(f'warning: duplicate terrain for cell {key}')
        cells[key] = t
    print(f'cells: {len(cells)} unique, x {min(k[0] for k in cells)}..{max(k[0] for k in cells)},'
          f' y {min(k[1] for k in cells)}..{max(k[1] for k in cells)},'
          f' world_form_id {sorted(set(t["world_id"] for t in terrains))}')

    # Validate the layout the bake relies on: dequantised vertices must sit at
    # qx0 + lx*128, qy0 + ly*128 with v = ly*17 + lx, and pos_bias at the cell origin.
    lx = np.arange(GRID * GRID) % GRID
    ly = np.arange(GRID * GRID) // GRID
    checked = 0
    for t in terrains:
        gx, gy = t['gx'], t['gy']
        ps, pb = t['pos_scale'], t['pos_bias']
        assert abs(pb[0] - gx * CELL) < 0.01 and abs(pb[1] - gy * CELL) < 0.01, \
            f'cell {(gx, gy)}: pos_bias {pb[:2]} is not the cell origin'
        for q, (keys, voff, woff, lcount, dropped) in enumerate(t['quads']):
            raw = np.frombuffer(data, dtype=np.uint8, count=GRID * GRID * 16,
                                offset=t['off'] + voff).reshape(GRID * GRID, 16)
            pq = raw[:, 0:8].copy().view('<i2').reshape(GRID * GRID, 4)
            vx = pq[:, 0] * ps[0] + pb[0]
            vy = pq[:, 1] * ps[1] + pb[1]
            qx0 = gx * CELL + (q & 1) * QUAD_SIDE
            qy0 = gy * CELL + (q >> 1) * QUAD_SIDE
            assert np.allclose(vx, qx0 + lx * VERT_STEP, atol=1e-3) and \
                np.allclose(vy, qy0 + ly * VERT_STEP, atol=1e-3), \
                f'cell {(gx, gy)} quadrant {q}: vertex grid is not the expected 17x17 layout'
            checked += 1
    print(f'vertex layout verified: {checked} quadrants at 128-unit spacing from the quadrant SW corner')

    maps = load_maps(maps_path)
    print(f'{maps_path.name}: {len(maps)} textures parsed')

    missing = {}
    records = []
    max_wsum = 0
    for t in sorted(terrains, key=lambda t: (t['gy'], t['gx'])):
        for q in range(4):
            keys, voff, woff, lcount, dropped = t['quads'][q]
            W = np.frombuffer(data, dtype=np.uint8, count=GRID * GRID * 4,
                              offset=t['off'] + woff).reshape(GRID * GRID, 4)
            max_wsum = max(max_wsum, int(W.sum(axis=1).max()))
            records.append((t['gx'], t['gy'], q, bake_quadrant(data, t, q, maps, missing)))
    print(f'weight model: max per-vertex sum of the 4 weight bytes {max_wsum}/255'
          + (' (raw-sum model, base weight unclamped)' if max_wsum > 255 else ''))

    with open(out_path, 'wb') as f:
        f.write(struct.pack('<I', len(records)))
        for gx, gy, q, tiled in records:
            f.write(struct.pack('<hhI', gx, gy, q))
            f.write(tiled.tobytes())
    size = out_path.stat().st_size
    assert size == 4 + len(records) * (8 + BAKE * BAKE * 2), f'{out_path}: unexpected size {size}'
    print(f'wrote {out_path}: u32 count {len(records)}, {len(records)} records'
          f' ({len(cells)} cells x 4 quadrants), {size} bytes')

    used = set()
    for t in terrains:
        for keys, voff, woff, lcount, dropped in t['quads']:
            used.update(k for k in keys[:lcount] if k)
    absent = sorted(k for k in used if k not in maps)
    print(f'layer keys used: {len(used)} distinct, missing from {maps_path.name}: {len(absent)}')
    for k in absent:
        print(f'  missing key {k:016x} (baked as white, {missing.get(k, 0)} quadrants)')
    if 0 in missing:
        print(f'  quadrants with no base texture (key 0, baked as white): {missing[0]}')


if __name__ == '__main__':
    main()
