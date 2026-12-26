"""Rebuild HOME Menu assets: python home96.py skyrim_logo.glb

A real 3D Extended-Banner style scene packed into bannertool's static CGFX
container (one COMMON model, one RGBA4444 atlas):
  * the supplied Skyrim emblem GLB, facing left, floating above;
  * an extruded, bevelled 3D "OpenSK" wordmark below;
  * no backdrop plane, frame or scenery: transparent silhouette only.

Requires Pillow, numpy, scipy and scikit-image.
"""
from pathlib import Path
import struct
import io
import sys
import json
import hashlib
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import distance_transform_edt
from skimage.measure import find_contours, approximate_polygon
import banner93 as b

OUT = Path(__file__).with_name("home96")
PREVIEW = b.ROOT / "build/home96"

ATLAS_W, ATLAS_H = 256, 128

# Atlas layout (atlas pixel coordinates, origin top-left):
#   steel LUT   x 8..135, y 8..31   (band 0 front, band 1 sides/back)
#   gold LUT    x 8..135, y 42..65  (band 0 bevel, band 1 sides/back)
#   wordmark    x 16..239, y 72..123
LUT_X, LUT_W, LUT_BAND = 8, 128, 12
STEEL_Y0, GOLD_Y0 = 8, 42
TEX_X0, TEX_Y0, TEX_W, TEX_PAD = 16, 72, 224, 2
TEX_GW = TEX_W - 2 * TEX_PAD

# Wordmark placement in banner space (x -13..13, y -7.5..5.5).
REGION_X0, REGION_YTOP = -8.0, -2.55
WORLD_PER_PX = 16.0 / TEX_W
FRONT_Z, BACK_Z, BEVEL_W = 0.28, -0.46, 0.020

# Dragon emblem placement (world units).
DRAGON_H, DRAGON_TOP, DRAGON_DEPTH = 6.6, 4.45, 5.5

GLB_SHA256 = "feeedaac5b22bf08850d320f44022a08a1fc03bb874b5fc96f234b61978862f3"
FONTS = ["georgiab.ttf", "GARABD.TTF", "BOOKOSB.TTF", "timesbd.ttf"]
WORDMARK = "OpenSK"


# ---------------------------------------------------------------------------
# 2D polygon helpers (contours from the wordmark raster, Y up)
# ---------------------------------------------------------------------------
def _signed_area(p):
    x, y = p[:, 0], p[:, 1]
    return 0.5 * float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y))


def _point_in_poly(pt, poly):
    x, y = pt
    px, py = poly[:, 0], poly[:, 1]
    qx, qy = np.roll(px, -1), np.roll(py, -1)
    cond = (py > y) != (qy > y)
    with np.errstate(divide="ignore", invalid="ignore"):
        xint = px + (y - py) * (qx - px) / (qy - py)
    return bool(np.sum(cond & (x < xint)) & 1)


def _orient(p, ccw):
    return p[::-1].copy() if (_signed_area(p) > 0) != ccw else p.copy()


def _seg_cross(a, b, c, d, eps=1e-12):
    ab, cd = b - a, d - c
    den = ab[0] * cd[1] - ab[1] * cd[0]
    if abs(den) < eps:
        return False
    t = ((c[0] - a[0]) * cd[1] - (c[1] - a[1]) * cd[0]) / den
    u = ((c[0] - a[0]) * ab[1] - (c[1] - a[1]) * ab[0]) / den
    return eps < t < 1 - eps and eps < u < 1 - eps


def _point_in_tri(p, a, b, c, eps=1e-9):
    def cr(u, v):
        return u[0] * v[1] - u[1] * v[0]
    return (cr(b - a, p - a) >= -eps and cr(c - b, p - b) >= -eps
            and cr(a - c, p - c) >= -eps)


def _remove_collinear(poly, eps=1e-8):
    p = [tuple(map(float, x)) for x in poly]
    changed = True
    while changed and len(p) > 3:
        changed = False
        for i in range(len(p)):
            a, b, c = np.array(p[i - 1]), np.array(p[i]), np.array(p[(i + 1) % len(p)])
            cr = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
            scale = max(1e-12, np.linalg.norm(b - a) * np.linalg.norm(c - b))
            if abs(cr) < eps * scale or np.linalg.norm(b - a) < 1e-9:
                del p[i]
                changed = True
                break
    return np.array(p)


def _bridge_holes(outer, holes):
    poly = [tuple(x) for x in outer]
    for hole in sorted(holes, key=lambda h: float(np.max(h[:, 0])), reverse=True):
        h = [tuple(x) for x in hole]
        hi = max(range(len(h)), key=lambda i: (h[i][0], -h[i][1]))
        m = np.array(h[hi])
        order = sorted(range(len(poly)), key=lambda i: float(np.sum((np.array(poly[i]) - m) ** 2)))
        best = None
        for oi in order:
            v = np.array(poly[oi])
            if np.linalg.norm(v - m) < 1e-9:
                best = oi
                break
            ok = True
            for k in range(len(poly)):
                if k == oi or (k + 1) % len(poly) == oi:
                    continue
                if _seg_cross(m, v, np.array(poly[k]), np.array(poly[(k + 1) % len(poly)])):
                    ok = False
                    break
            if ok:
                for k in range(len(h)):
                    if k == hi or (k + 1) % len(h) == hi:
                        continue
                    if _seg_cross(m, v, np.array(h[k]), np.array(h[(k + 1) % len(h)])):
                        ok = False
                        break
            if ok and not _point_in_poly((m + v) / 2, outer):
                ok = False
            if ok:
                best = oi
                break
        if best is None:
            best = order[0]
        hseq = h[hi:] + h[:hi + 1]
        poly = poly[:best + 1] + hseq + [poly[best]] + poly[best + 1:]
    return np.array(poly)


def _ear_clip(poly):
    idx = list(range(len(poly)))
    tris = []
    guard = 0
    while len(idx) > 3:
        guard += 1
        if guard > 200000:
            raise RuntimeError("ear clipping stalled")
        m = len(idx)
        ear = False
        for k in range(m):
            ia, ib, ic = idx[k - 1], idx[k], idx[(k + 1) % m]
            a, b, c = poly[ia], poly[ib], poly[ic]
            if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) <= 1e-12:
                continue
            ok = True
            for j in idx:
                if j in (ia, ib, ic):
                    continue
                p = poly[j]
                if any(abs(p[0] - q[0]) < 1e-9 and abs(p[1] - q[1]) < 1e-9 for q in (a, b, c)):
                    continue
                if _point_in_tri(p, a, b, c):
                    ok = False
                    break
            if ok:
                tris.append((ia, ib, ic))
                del idx[k]
                ear = True
                break
        if not ear:
            removed = False
            for k in range(m):
                ia, ib, ic = idx[k - 1], idx[k], idx[(k + 1) % m]
                a, b, c = poly[ia], poly[ib], poly[ic]
                cr = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
                if abs(cr) <= 1e-9 or (a == b).all():
                    del idx[k]
                    removed = True
                    break
            if not removed:
                for k in range(m):
                    ia, ib, ic = idx[k - 1], idx[k], idx[(k + 1) % m]
                    a, b, c = poly[ia], poly[ib], poly[ic]
                    if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 1e-12:
                        tris.append((ia, ib, ic))
                        del idx[k]
                        ear = True
                        break
                if not ear:
                    raise RuntimeError("ear clipping failed")
    if len(idx) == 3:
        ia, ib, ic = idx
        a, b, c = poly[ia], poly[ib], poly[ic]
        if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 1e-12:
            tris.append((ia, ib, ic))
    return tris


def _triangulate(outer, holes):
    merged = _remove_collinear(_bridge_holes(outer, holes))
    tris_i = _ear_clip(merged)
    tris = np.array([[merged[i] for i in tri] for tri in tris_i]) if tris_i else np.zeros((0, 3, 2))
    if len(tris) == 0:
        raise RuntimeError("empty triangulation")
    expected = abs(_signed_area(outer)) - sum(abs(_signed_area(h)) for h in holes)
    area = 0.5 * np.sum(np.abs((tris[:, 1, 0] - tris[:, 0, 0]) * (tris[:, 2, 1] - tris[:, 0, 1])
                               - (tris[:, 2, 0] - tris[:, 0, 0]) * (tris[:, 1, 1] - tris[:, 0, 1])))
    if abs(area - expected) > 1e-3 * max(1.0, expected):
        raise RuntimeError(f"triangulation area mismatch: {area} vs {expected}")
    return tris


def _inset_loop(p, width):
    prev, nxt = np.roll(p, 1, axis=0), np.roll(p, -1, axis=0)
    e1, e2 = p - prev, nxt - p
    l1 = np.maximum(1e-12, np.linalg.norm(e1, axis=1))
    l2 = np.maximum(1e-12, np.linalg.norm(e2, axis=1))
    n1 = np.stack([-e1[:, 1] / l1, e1[:, 0] / l1], axis=1)
    n2 = np.stack([-e2[:, 1] / l2, e2[:, 0] / l2], axis=1)
    dot = np.clip(np.sum(n1 * n2, axis=1), -0.95, 0.95)
    m = (n1 + n2) / (1.0 + dot[:, None])
    ml = np.linalg.norm(m, axis=1)
    m *= np.minimum(1.0, 2.2 / np.maximum(1e-9, ml))[:, None]
    return p + width * m


# ---------------------------------------------------------------------------
# Wordmark texture and 3D geometry
# ---------------------------------------------------------------------------
def _font():
    for name in FONTS:
        path = Path("C:/Windows/Fonts") / name
        if path.exists():
            return path
    for name in FONTS:
        try:
            ImageFont.truetype(name, 12)
            return Path(name)
        except OSError:
            pass
    raise FileNotFoundError("no bold serif font found for the OpenSK wordmark")


def _lut(stops):
    t = np.linspace(0, 1, LUT_W)
    ts = [s[0] for s in stops]
    cols = np.array([s[1] for s in stops], np.float32)
    return np.stack([np.interp(t, ts, cols[:, c]) for c in range(3)], axis=1).astype(np.uint8)


STEEL_FRONT = _lut([(0, (10, 16, 26)), (.18, (34, 48, 68)), (.40, (88, 112, 142)),
                    (.62, (150, 176, 204)), (.80, (214, 228, 242)), (.92, (248, 250, 250)),
                    (1, (255, 248, 226))])
STEEL_SIDE = _lut([(0, (5, 9, 16)), (.25, (20, 30, 46)), (.55, (62, 80, 104)),
                   (.80, (132, 154, 180)), (1, (220, 232, 246))])
GOLD_FRONT = _lut([(0, (52, 26, 8)), (.18, (112, 58, 14)), (.40, (188, 110, 28)),
                   (.60, (236, 166, 50)), (.78, (254, 214, 116)), (.90, (255, 242, 196)),
                   (1, (255, 253, 235))])
GOLD_SIDE = _lut([(0, (22, 10, 4)), (.25, (62, 30, 9)), (.55, (118, 65, 18)),
                  (.80, (182, 112, 36)), (1, (236, 184, 90))])


def _atlas_luts(atlas):
    atlas[STEEL_Y0:STEEL_Y0 + LUT_BAND, LUT_X:LUT_X + LUT_W] = STEEL_FRONT
    atlas[STEEL_Y0 + LUT_BAND:STEEL_Y0 + 2 * LUT_BAND, LUT_X:LUT_X + LUT_W] = STEEL_SIDE
    atlas[GOLD_Y0:GOLD_Y0 + LUT_BAND, LUT_X:LUT_X + LUT_W] = GOLD_FRONT
    atlas[GOLD_Y0 + LUT_BAND:GOLD_Y0 + 2 * LUT_BAND, LUT_X:LUT_X + LUT_W] = GOLD_SIDE


def _style_wordmark(mask, size):
    hm, wm = mask.shape
    d = distance_transform_edt(mask).astype(np.float32)
    yy, xx = np.mgrid[:hm, :wm].astype(np.float32)
    t = yy / max(1, hm - 1)
    ts = [0, .16, .36, .58, .78, 1.0]
    cols = np.array([(255, 250, 226), (255, 236, 166), (250, 202, 96),
                     (222, 152, 48), (164, 92, 26), (98, 48, 12)], np.float32)
    fill = np.stack([np.interp(t, ts, cols[:, c]) for c in range(3)], axis=-1)

    bw = max(2.0, 0.095 * hm)
    bh = 0.075 * hm
    s = np.clip(d / bw, 0, 1)
    s = s * s * (3 - 2 * s)
    gy, gx = np.gradient(s * bh)
    inv = 1.0 / np.sqrt(gx * gx + gy * gy + 1.0)
    nx, ny, nz = -gx * inv, -gy * inv, inv
    # light from upper-left in image space (x right, y down)
    diff = np.clip(nx * -0.45 + ny * -0.65 + nz * 0.60, 0, 1)
    rel = diff / 0.60
    shade = np.clip(0.56 + 0.44 * rel, 0.42, 1.32)
    col = fill * shade[..., None]
    spec = np.clip((rel - 1.08) * 1.6, 0, 1) ** 1.5
    col += spec[..., None] * np.array([155, 140, 105], np.float32)

    # crisp dark bronze rim inside the silhouette, then softly cut edges
    rim = max(1.5, 0.040 * hm)
    edge = np.clip(d / rim, 0, 1) ** 1.4
    dark = np.array([27, 14, 7], np.float32)
    inside = dark + (col - dark) * edge[..., None]
    out = np.where(mask[..., None], inside, dark)
    hi = Image.fromarray(np.clip(out, 0, 255).astype(np.uint8), "RGB")
    return hi.resize(size, Image.Resampling.LANCZOS)


def _text_assets(atlas):
    font = ImageFont.truetype(str(_font()), 420)
    probe = Image.new("L", (8, 8))
    bb = ImageDraw.Draw(probe).textbbox((0, 0), WORDMARK, font=font)
    pad0 = 32
    canvas = Image.new("L", (bb[2] - bb[0] + 2 * pad0, bb[3] - bb[1] + 2 * pad0), 0)
    ImageDraw.Draw(canvas).text((pad0 - bb[0], pad0 - bb[1]), WORDMARK, font=font, fill=255)
    arr = np.asarray(canvas) > 127
    ys, xs = np.where(arr)
    mask = arr[ys.min():ys.max() + 1, xs.min():xs.max() + 1].copy()
    hm, wm = mask.shape
    gh = int(round(TEX_GW * hm / wm))
    th = gh + 2 * TEX_PAD
    if TEX_Y0 + th > ATLAS_H - 2:
        raise RuntimeError("wordmark atlas region overflows")

    # Render the stylised front face into the padded atlas region.
    dark = (27, 14, 7)
    atlas[TEX_Y0:TEX_Y0 + th, TEX_X0:TEX_X0 + TEX_W] = dark
    region = _style_wordmark(mask, (TEX_GW, gh))
    atlas[TEX_Y0 + TEX_PAD:TEX_Y0 + TEX_PAD + gh,
          TEX_X0 + TEX_PAD:TEX_X0 + TEX_PAD + TEX_GW] = np.asarray(region)

    # Trace the glyph contours at high resolution and lift them into world space.
    contours = find_contours(np.pad(mask.astype(np.uint8), 1), 0.5)
    hi_loops = []
    for c in contours:
        c = c.copy()
        c[:, 0] -= 1
        c[:, 1] -= 1
        if np.allclose(c[0], c[-1]):
            c = c[:-1]
        simp = approximate_polygon(np.vstack([c, c[:1]]), 0.9)[:-1]
        if len(simp) >= 3:
            hi_loops.append(simp)  # (row, col) high-res pixels

    def hi_to_uv(p):
        x_hi, y_hi = p[:, 1], p[:, 0]
        return (TEX_X0 + TEX_PAD + x_hi / wm * TEX_GW,
                TEX_Y0 + TEX_PAD + y_hi / hm * gh)

    def uv_to_world(u, v):
        return (REGION_X0 + (u - TEX_X0) * WORLD_PER_PX,
                REGION_YTOP - (v - TEX_Y0) * WORLD_PER_PX)

    def world_to_uv(x, y):
        return (TEX_X0 + (x - REGION_X0) / WORLD_PER_PX,
                TEX_Y0 + (REGION_YTOP - y) / WORLD_PER_PX)

    world_loops = []
    for l in hi_loops:
        u, v = hi_to_uv(l)
        x, y = uv_to_world(u, v)
        world_loops.append(np.stack([x, y], axis=1))

    areas = [_signed_area(p) for p in world_loops]
    depths = []
    for i, p in enumerate(world_loops):
        depths.append(sum(1 for j, q in enumerate(world_loops)
                          if i != j and abs(areas[j]) > abs(areas[i]) and _point_in_poly(p[0], q)))
    groups = []
    for i, p in enumerate(world_loops):
        if depths[i] % 2 == 0:
            groups.append({"outer": _orient(p, True), "holes": [], "area": abs(areas[i])})
    for i, p in enumerate(world_loops):
        if depths[i] % 2 == 1:
            cands = [g for g in groups if _point_in_poly(p[0], g["outer"])]
            min(cands, key=lambda g: g["area"])["holes"].append(_orient(p, False))

    bevel = BEVEL_W
    for attempt in range(3):
        try:
            out_groups = []
            total_area = orig_area = 0.0
            for g in groups:
                outer = g["outer"]
                holes = g["holes"]
                ins_outer = _inset_loop(outer, bevel)
                ins_holes = [_inset_loop(h, bevel) for h in holes]
                if _signed_area(ins_outer) <= 0 or any(_signed_area(h) >= 0 for h in ins_holes):
                    raise RuntimeError("bevel inset inverted")
                front_tris = _triangulate(ins_outer, ins_holes)
                back_tris = _triangulate(outer, holes)
                for tri in front_tris:
                    c = tri.mean(0)
                    if not _point_in_poly(c, ins_outer) or any(_point_in_poly(c, h) for h in ins_holes):
                        raise RuntimeError("bevel inset triangulation escaped")
                out_groups.append({
                    "loops": [(outer, ins_outer)] + [(h, ih) for h, ih in zip(holes, ins_holes)],
                    "front_tris": front_tris, "back_tris": back_tris,
                })
                total_area += sum(0.5 * abs((t[1, 0] - t[0, 0]) * (t[2, 1] - t[0, 1])
                                            - (t[2, 0] - t[0, 0]) * (t[1, 1] - t[0, 1])) for t in front_tris)
                orig_area += abs(_signed_area(outer)) - sum(abs(_signed_area(h)) for h in holes)
            if total_area <= 0.05 * orig_area:
                raise RuntimeError("bevel inset lost the wordmark")
            if attempt:
                print(f"wordmark bevel narrowed to {bevel:.3f}")
            return {"groups": out_groups, "region": (TEX_X0, TEX_Y0, TEX_W, th),
                    "world_to_uv": world_to_uv, "bevel": bevel}
        except RuntimeError:
            bevel *= 0.5
            if attempt == 2:
                raise
    raise RuntimeError("unreachable")


# ---------------------------------------------------------------------------
# Supplied Skyrim emblem GLB
# ---------------------------------------------------------------------------
def logo(path):
    raw = Path(path).read_bytes()
    if hashlib.sha256(raw).hexdigest() != GLB_SHA256:
        raise ValueError("Expected the credited Sketchfab GLB export; layout differs between exports")
    n = struct.unpack_from("<I", raw, 12)[0]
    doc = json.loads(raw[20:20 + n])
    extras = doc.get("asset", {}).get("extras", {})
    if "saliam" not in extras.get("author", "") or "CC-BY-4.0" not in extras.get("license", ""):
        raise ValueError("GLB attribution metadata changed")
    buf = raw[28 + n:]

    def view(i):
        part = doc["bufferViews"][i]
        start = part.get("byteOffset", 0)
        return buf[start:start + part["byteLength"]]

    def array(i, cols):
        acc = doc["accessors"][i]
        return np.frombuffer(view(acc["bufferView"]), {5126: "<f4", 5125: "<u4"}[acc["componentType"]],
                             acc["count"] * cols, acc.get("byteOffset", 0)).reshape(-1, cols)

    transform = np.eye(4)
    for i in (0, 4):
        transform = transform @ np.array(doc["nodes"][i]["matrix"]).reshape(4, 4).T
    # Turn around the vertical axis: left-facing head, unchanged winding.
    mat = np.diag([-1, 1, -1]) @ transform[:3, :3]
    xyz = array(0, 3) @ mat.T
    xyz -= (xyz.min(0) + xyz.max(0)) / 2
    xyz *= DRAGON_H / np.ptp(xyz[:, 1])
    xyz[:, 2] *= DRAGON_DEPTH
    xyz[:, 1] += DRAGON_TOP - DRAGON_H / 2

    normal = array(1, 3) @ np.linalg.inv(mat)
    normal[:, 2] /= DRAGON_DEPTH
    normal /= np.maximum(1e-8, np.linalg.norm(normal, axis=1, keepdims=True))
    uv = array(2, 2)
    tris = array(3, 1).reshape(-1, 3)

    tex = np.asarray(Image.open(io.BytesIO(view(3))).convert("RGB"), np.float32) / 255.0
    th, tw = tex.shape[:2]
    u = np.clip((uv[:, 0] * tw).astype(int), 0, tw - 1)
    v = np.clip((uv[:, 1] * th).astype(int), 0, th - 1)
    rgb = tex[v, u]
    tone = np.clip(rgb @ np.array([0.30, 0.59, 0.11], np.float32), 0, 1)

    light = normal @ np.array([-0.35, 0.62, 0.70], np.float32)
    # The HOME Menu light is camera-relative: relight the rear shell for its view.
    light = np.where(normal[:, 2] < -0.5,
                     normal @ np.array([0.35, 0.62, -0.70], np.float32), light)
    h_norm = (xyz[:, 1] - (DRAGON_TOP - DRAGON_H)) / DRAGON_H
    shade = np.clip(0.14 + 0.52 * np.maximum(light, 0) + 0.60 * tone + 0.14 * (h_norm - 0.5), 0, 1)
    side = np.abs(normal[:, 2]) < 0.35
    u_px = LUT_X + 0.5 + shade * (LUT_W - 2)
    v_px = STEEL_Y0 + LUT_BAND / 2 + np.where(side, LUT_BAND, 0)
    return xyz, np.stack([u_px, v_px], axis=1), tris


# ---------------------------------------------------------------------------
# Atlas and CGFX mesh
# ---------------------------------------------------------------------------
def art():
    atlas = np.zeros((ATLAS_H, ATLAS_W, 3), np.uint8)
    atlas[:] = (8, 10, 14)
    _atlas_luts(atlas)
    text = _text_assets(atlas)
    # icon.png stays the separate, hand-preserved SMDH icon.
    if not (OUT / "icon.png").exists():
        raise FileNotFoundError("home96/icon.png is missing (separate SMDH icon)")
    return Image.fromarray(atlas, "RGB"), text


def _mesh(tiles, dragon, text):
    # Rebuild the IMAG section of bannertool's CGFX: float3 + UV vertices,
    # bottom-left UV origin, unsigned-short indices.
    header = bytearray(b.cgfx_from_tiles(tiles)[:0x1500])
    ids = {}
    vertices = bytearray()
    faces = []

    def vertex(x, y, z, u, v):
        key = (round(float(x), 6), round(float(y), 6), round(float(z), 6),
               round(float(u), 3), round(float(v), 3))
        if key not in ids:
            ids[key] = len(ids)
            vertices.extend(struct.pack("<5f", x, y, z, u / 256.0, 1.0 - v / 128.0))
        return ids[key]

    def gold_uv(shade, band):
        return (LUT_X + 0.5 + np.clip(shade, 0, 1) * (LUT_W - 2),
                GOLD_Y0 + band * LUT_BAND + LUT_BAND / 2)

    w2uv = text["world_to_uv"]
    # Extruded wordmark: front, back, chamfered bevel and side walls.
    for g in text["groups"]:
        for tri in g["front_tris"]:
            faces.append(tuple(vertex(x, y, FRONT_Z, *w2uv(x, y)) for x, y in tri))
        for tri in g["back_tris"]:
            faces.append(tuple(vertex(x, y, BACK_Z, *w2uv(x, y)) for x, y in tri[::-1]))
        for orig, inset in g["loops"]:
            n = len(orig)
            for i in range(n):
                j = (i + 1) % n
                a, c = orig[i], orig[j]
                qa, qc = inset[i], inset[j]
                d = c - a
                dl = max(1e-12, np.linalg.norm(d))
                n_out = np.array([d[1] / dl, -d[0] / dl])  # outward (solid is on the left)
                lit = float(n_out @ np.array([-0.50, 0.66]))
                # Side wall: back rim -> silhouette rim at z=0.
                s_side = np.clip(0.10 + 0.62 * max(0.0, lit), 0, 0.95)
                ub, vb = gold_uv(max(0.0, s_side - 0.05), 1)
                uf, vf = gold_uv(min(0.98, s_side + 0.10), 1)
                A = vertex(a[0], a[1], BACK_Z, ub, vb)
                B = vertex(c[0], c[1], BACK_Z, ub, vb)
                C = vertex(c[0], c[1], 0.0, uf, vf)
                D = vertex(a[0], a[1], 0.0, uf, vf)
                faces.extend([(A, B, C), (A, C, D)])
                # Bevel: silhouette rim at z=0 -> inset front face.
                s_bev = np.clip(0.30 + 0.70 * max(0.0, lit), 0, 1)
                uo, vo = gold_uv(s_bev * 0.88, 0)
                ui, vi = gold_uv(min(1.0, s_bev * 1.06 + 0.03), 0)
                A = vertex(a[0], a[1], 0.0, uo, vo)
                B = vertex(c[0], c[1], 0.0, uo, vo)
                C = vertex(qc[0], qc[1], FRONT_Z, ui, vi)
                D = vertex(qa[0], qa[1], FRONT_Z, ui, vi)
                faces.extend([(A, B, C), (A, C, D)])

    xyz, uv, tris = dragon
    lookup = [vertex(p[0], p[1], p[2], uv[i, 0], uv[i, 1]) for i, p in enumerate(xyz)]
    faces.extend(tuple(lookup[i] for i in tri) for tri in tris)

    if len(ids) >= 65536:
        raise ValueError("too many vertices for 16-bit CGFX indices")
    indices = bytearray(np.asarray(faces, dtype="<u2").tobytes())
    print(len(ids), "vertices", len(faces), "triangles")
    print(f"wordmark bevel {text['bevel']:.3f} world units")

    def word(offset, value):
        struct.pack_into("<I", header, offset, value)

    indices.extend(bytes(-len(indices) % 4))
    word(0xE08, 0x1403)  # GL_UNSIGNED_SHORT
    word(0xE10, len(faces) * 6)
    word(0xE48, len(vertices))
    word(0xE4C, len(header) + len(indices) - 0xE4C)
    struct.pack_into("<f", header, 0xDD0, 2.4)
    data = header + indices + vertices
    data.extend(bytes(-len(data) % 128))
    struct.pack_into("<I", data, 0x1054, len(data) - 0x1054)
    data.extend(tiles)
    struct.pack_into("<I", data, 0x0C, len(data))
    struct.pack_into("<I", data, 0x14FC, len(data) - 0x14F8)
    return bytes(data)


if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    PREVIEW.mkdir(exist_ok=True, parents=True)
    im, text = art()
    q, preview = b.quantize_rgba4444(im)
    Image.fromarray(preview).save(PREVIEW / "atlas.png")
    model = _mesh(b.tile_rgba4444(q), logo(sys.argv[1]), text)
    silent = b.build_cwav(bytes(12800), 2, 32000)
    (OUT / "banner.bnr").write_bytes(b.build_cbmd(model, silent))
