"""Verify the extracted ExeFS banner/icon and rasterise the packed 3D CGFX."""
from pathlib import Path
import struct
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import banner93 as b

VIEW_W, VIEW_H = 720, 360
SUPERSAMPLE = 2


def decode(exefs):
    smdh = (exefs / "icon.bin").read_bytes()
    assert smdh[:4] == b"SMDH" and len(smdh) == 0x36c0
    for offset in range(8, 8 + 12 * 512, 512):
        name, desc, publisher = [smdh[offset + i:offset + j].decode("utf-16le").split("\0")[0]
                                 for i, j in [(0, 128), (128, 384), (384, 512)]]
        assert name == "OpenSK: Skyrim" and "New Nintendo 3DS" in desc and publisher == "OpenSK Project"
    flags = struct.unpack_from("<I", smdh, 0x2028)[0]
    assert flags == 0x141, f"unexpected SMDH flags {flags:#x}"
    assert len(set(smdh[0x2040:0x24c0])) > 16 and len(set(smdh[0x24c0:])) > 16
    raw = (exefs / "banner.bin").read_bytes()
    assert raw == Path(__file__).with_name("home96").joinpath("banner.bnr").read_bytes()
    assert raw[:4] == b"CBMD"
    data, _ = b.lz11_decompress(raw, struct.unpack_from("<I", raw, 8)[0])
    assert len(data) < 512 * 1024, "CGFX must stay below the 512 KiB banner guideline"

    def word(o):
        return struct.unpack_from("<I", data, o)[0]

    assert word(12) == len(data) == 0x14F8 + word(0x14FC)
    assert word(0xE08) == 0x1403 and word(0xE10) == word(0xE10) // 6 * 6 and word(0xE10) > 0
    assert word(0xE48) % 20 == 0 and word(0xE48) // 20 < 65536

    def block(o, n):
        start = o + word(o)
        assert start + n <= len(data)
        return data[start:start + n]

    faces = np.frombuffer(block(0xE14, word(0xE10)), dtype="<u2").reshape(-1, 3)
    vertices = np.frombuffer(block(0xE4C, word(0xE48)), dtype="<f4").reshape(-1, 5)
    assert faces.max() < len(vertices)
    assert len(faces) > 2500 and len(vertices) > 2000
    assert vertices[:, 2].min() < -0.45 and vertices[:, 2].max() > 0.4
    assert vertices[:, 0].min() > -13.2 and vertices[:, 0].max() < 13.2
    assert vertices[:, 1].min() > -7.6 and vertices[:, 1].max() < 5.6

    tex = np.frombuffer(block(0x1054, 65536), dtype="<u2")
    y, x = np.mgrid[:128, :256]
    tile = ((y // 8) * 32 + x // 8) * 64
    for i in range(3):
        tile += (((x >> i) & 1) + 2 * ((y >> i) & 1)) << (2 * i)
    image = (((tex[tile, None] >> [12, 8, 4]) & 15) * 17).astype(np.uint8)
    # Steel and gold palette strips plus the non-empty wordmark region.
    assert image[8:32, 8:136].min() < 30 and image[8:32, 8:136].max() > 220
    assert image[42:66, 8:136].min() < 30 and image[42:66, 8:136].max() > 220
    assert image[72:124, 16:240].std() > 20

    # Silent BCWAV placeholder: present but no music (all samples zero, <= 3 s).
    cwav_off = struct.unpack_from("<I", raw, 0x84)[0]
    assert cwav_off and cwav_off % 16 == 0
    cwav = b.parse_cwav(raw[cwav_off:])
    assert cwav["channels"] == 2 and cwav["sample_rate"] == 32000 and cwav["loop"] == 0
    assert cwav["loop_end"] * 2 <= 3 * cwav["sample_rate"]
    for ch in cwav["channel_data"]:
        assert not np.any(np.frombuffer(ch, dtype="<i2"))

    print(name, "|", desc, "|", publisher, "| SMDH flags", hex(flags))
    print(len(vertices), "vertices", len(faces), "triangles",
          f"z [{vertices[:, 2].min():.2f}, {vertices[:, 2].max():.2f}]",
          f"CGFX {len(data)} bytes, silent BCWAV {len(raw) - cwav_off} bytes")
    return vertices, faces, image


def render(vertices, faces, image, angle, width=VIEW_W, height=VIEW_H):
    W, H = width * SUPERSAMPLE, height * SUPERSAMPLE
    a = np.radians(angle)
    v = vertices.copy()
    x, y, z = vertices[:, :3].T
    scale = W / 26.0
    v[:, 0] = W / 2 + scale * (x * np.cos(a) + z * np.sin(a))
    v[:, 1] = H / 2 - scale * (y + 1.0)
    v[:, 2] = z * np.cos(a) - x * np.sin(a)
    depth = np.full((H, W), -np.inf, np.float32)
    canvas = np.zeros((H, W, 4), np.uint8)
    for tri in faces:
        p, q, r = v[tri]
        u, w = q - p, r - p
        det = u[0] * w[1] - u[1] * w[0]
        if det >= 0:
            continue
        l = max(0, int(np.floor(v[tri, :2].min(axis=0)[0])))
        t = max(0, int(np.floor(v[tri, :2].min(axis=0)[1])))
        h = min(W, int(np.ceil(v[tri, :2].max(axis=0)[0])) + 1)
        k = min(H, int(np.ceil(v[tri, :2].max(axis=0)[1])) + 1)
        if h <= l or k <= t:
            continue
        j, i = np.mgrid[t:k, l:h]
        s = ((i - p[0]) * w[1] - (j - p[1]) * w[0]) / det
        f = ((j - p[1]) * u[0] - (i - p[0]) * u[1]) / det
        zz = p[2] + s * u[2] + f * w[2]
        hit = (s >= -1e-5) & (f >= -1e-5) & (s + f <= 1.00001) & (zz > depth[j, i])
        if not hit.any():
            continue
        depth[j[hit], i[hit]] = zz[hit]
        uv = p[3:] + s[hit, None] * u[3:] + f[hit, None] * w[3:]
        rows = np.clip(((1.0 - uv[:, 1]) * 128).astype(int), 0, 127)
        cols = np.clip((uv[:, 0] * 256).astype(int), 0, 255)
        canvas[j[hit], i[hit], :3] = image[rows, cols]
        canvas[j[hit], i[hit], 3] = 255
    rgba = Image.fromarray(canvas, "RGBA")
    return b._premultiplied_resize(rgba, (width, height))


def _font(size):
    for name in ("segoeuib.ttf", "arialbd.ttf"):
        path = Path("C:/Windows/Fonts") / name
        if path.exists():
            return ImageFont.truetype(str(path), size)
    return ImageFont.load_default()


def compose_preview(views, out_path):
    tiles = [("FRONT  0°", views[0]), ("TURN  -35°", views[1]),
             ("TURN  +35°", views[2]), ("REAR  180°", views[3])]
    sheet = Image.new("RGB", (VIEW_W * 2, VIEW_H * 2))
    rng = np.random.default_rng(96)
    # Neutral checkerboard: preview only, shows the banner has no backdrop.
    yy, xx = np.mgrid[:VIEW_H * 2, :VIEW_W * 2]
    check = (((xx // 18) + (yy // 18)) & 1)
    base = np.where(check[..., None], np.array([34, 38, 46]), np.array([28, 32, 39])).astype(np.uint8)
    sheet = Image.fromarray(base, "RGB")
    pen = ImageDraw.Draw(sheet)
    font = _font(18)
    for idx, (label, view) in enumerate(tiles):
        ox, oy = (idx % 2) * VIEW_W, (idx // 2) * VIEW_H
        tile = Image.new("RGB", (VIEW_W, VIEW_H), (30, 34, 41))
        tile.paste(view, (0, 0), view)
        sheet.paste(tile, (ox, oy))
        pen.rectangle((ox + 14, oy + 12, ox + 152, oy + 40), fill=(18, 21, 27))
        pen.text((ox + 24, oy + 16), label, font=font, fill=(210, 216, 228))
    sheet.save(out_path)


if __name__ == "__main__":
    folder = Path(sys.argv[1])
    model = decode(folder)
    vertices, faces, image = model
    out_dir = folder.parent
    Image.fromarray(image).save(out_dir / "atlas.png")
    Image.fromarray(image).resize((512, 256), Image.Resampling.NEAREST).save(out_dir / "atlas_2x.png")
    views = []
    for label, angle in (("0", 0), ("-35", -35), ("35", 35), ("180", 180)):
        img = render(*model, angle)
        img.save(out_dir / f"home96-{label}.png")
        views.append(img)
    compose_preview(views, out_dir / "preview.png")
    front = np.asarray(views[0])[..., 3] > 16
    assert not front[:24, :].any() and not front[-24:, :].any()
    assert not front[:, :24].any() and not front[:, -24:].any()
    coverage = front.mean()
    assert 0.05 < coverage < 0.50, f"unexpected silhouette coverage {coverage:.2f}"
    rows = front.any(axis=1)
    edges = np.flatnonzero(np.diff(np.r_[0, rows.astype(int), 0]))
    spans = edges.reshape(-1, 2)
    assert len(spans) >= 2, "dragon and wordmark should be separate vertical clusters"
    gap = int(np.max(spans[1:, 0] - spans[:-1, 1]))
    assert gap >= 4, f"no clear vertical separation between dragon and wordmark ({gap}px)"
    print(f"front silhouette coverage {coverage:.2%}; transparent gap between dragon and wordmark {gap}px")
    print("previews:", out_dir / "preview.png", out_dir / "home96-0.png",
          out_dir / "home96--35.png", out_dir / "home96-35.png", out_dir / "home96-180.png")
