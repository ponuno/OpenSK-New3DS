"""Build the OpenSK 3DS Home Menu banner (CBMD + CGFX texture + BCWAV tune).

All visuals and audio come from the installed Skyrim LE data directory; only the
derived 3DS files end up under build/banner93/ and nothing from the game is
stored in source:

  * logo mesh:    meshes/interface/logo/logo.nif (Skyrim - Meshes.bsa), rendered
                  with title_dragon93.py from its original normal/diffuse DDS
                  textures (textures/interface/objects/logo02_[dn].dds); the
                  composition flips it horizontally (as title93.py does) so the
                  official emblem faces the correct way, leaving the source
                  render untouched;
  * banner tune:  sound/fx/ui/ui_levelup.wav (Skyrim - Sounds.bsa). CBMD embeds
                  a BCWAV (CWAV) whose channels must be 2 and whose duration
                  must be <= 3 s (3dbrew CBMD/BCWAV; bannertool enforcement).
                  The original clip is 10.30 s, so the iconic swell + impact +
                  decay window is selected (default 1.90..4.85 s, 2.95 s), with
                  short cosine fades and no resampling (44100 Hz stereo PCM16).

3DS Home Menu banner layout (matches bannertool 1.0 / 3dbrew / local makerom):
  CBMD header 0x88 bytes: "CBMD", u32 zero, u32 cgfxOffsets[14], 0x44 padding,
  u32 cwavOffset at 0x84.  offset 0x88 = LZ11(CGFX), padded to 0x10 bytes, then
  BCWAV.  The CGFX is the standard bannertool banner model (256x128 RGBA4444
  texture, 8x8 Morton tiles) taken from bannertool's open-source static header
  (3ds/data.h, BSD-2-Clause), with only the texture pixels replaced.

Usage:
    python engine/app/ctr/banner93.py [--data SKYRIM_DATA] [--out DIR]
                                      [--dragon PNG] [--height 1024] [--ssaa 3]
                                      [--audio-start 1.90] [--audio-seconds 2.95]

Outputs (default build/banner93/):
    banner.bnr               final CBMD Home Menu banner (makerom -banner)
    banner_preview.png       256x128 full-colour composition preview
    banner_4444.png          256x128 RGBA4444 quantised preview (as displayed)
    dragon_source.png        high-resolution render of the genuine logo mesh
    ui_levelup_banner_clip.wav  selected 2.95 s stereo PCM16 sound clip
    banner_sound.cwav        standalone BCWAV (CWAV) embedded in banner.bnr
    banner.cgfx              decompressed CGFX payload for inspection
    banner93_report.txt      sizes, formats, SHA-256 of every output
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import io
import math
import os
import struct
import sys
import wave
import zlib
from pathlib import Path
from typing import Optional, Sequence

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent.parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
import title_dragon93 as td  # noqa: E402  (genuine NIF/DDS renderer)

DEFAULT_DATA = Path("C:/Program Files (x86)/Steam/steamapps/common/Skyrim/Data")
DEFAULT_OUT = ROOT / "build" / "banner93"
AUDIO_PATH = "sound/fx/ui/ui_levelup.wav"
BANNER_W, BANNER_H = 256, 128
CGFX_TEX_OFFSET = 0x1580
CGFX_SIZE = 0x11580

# zlib+base85 of bannertool's static banner CGFX header up to the texture data
# (bannertool 3ds/data.h BANNER_CGFX_HEADER, 0x1580 bytes; no game data).
_CGFX_HEADER_B85 = """
c-
qBSZHQD=7(VCD$Ik5T%&fLXP@!yFzhoOVL9lRUXYwPQX4zRvFwMKWciqwXa^|iWW{e+%6oqI>NR+65f&xpZKSCQC_(MT5$jr=Av#
`KyL4Q=!bM85J?wPyuDN+Z{-uHRW^PZ3Qyyrb<HnME#s?tB*1jSXHMTr6-
8XgK?g^EJf3ID!B{<{)g5gD2*#x0>xsjbiWOUcmyA;AXRg@XG!xV@-
*2?<4F(UnlP<pLIuifR@I>ZBnRmsqt{sn%9c*BYPA%Us_U@ts2|=WZ5{kC1UU_N;^ZWu;gP^NS+!UKOj{>L+9X(te{Kg=_;pDaLa
^vmIEc^?kfl%wj#bDL0=uYoG16{Ms$P9_ic69zTpeoLm)}0omuTA2+}IEa$O5ANlzD726!-
ID1mG+kIrN>!6R@nm#(<<8g=5waXfhd@b#T+a@zO3~pZVd!_a^+Zx)W`BNXC+YGViPRWN3!F7rG8~&u6%hn>hYK$@tB~zW~1M*tR
_kSk(?}hvVWk?~914kjJDI24mtOOo~JWkm<+Q>%WU66+<n~R&g27E+d7ur7nJ_$K#U@tiZd{x+cfUg5PG1(0U?jUYVvRC2l?ZA%$
M}aRH>*yp=;8EaLjPZPA6Yy?eKWZoOlfA$nLf(&d9|@2zflmX!2OJ<><X7OEz@Gwlp+`T?e7A!im0xg1j-k#Md7!JxdD_=e#-
5)c??hDsoZD3;cZ^8<E07bYU-
|jo$$T@;7D)WdkRL%k<md4v^BrbhlK4MB{<9r11%AlJ7iWf?Yq$89z&`=pFV4KocM18h#Qz@reZVupUuWZsm?i~@e-
Zo<;GeL^IUC=M@rcC#4*UhcpZIvN%Y5^U-Y4-dfbRg_0sbBv-z(%RUW@-
N_~(EJ!9Qr@w+s20#aGUQe;7FEW3grN<(#n7TcMltBW$wJ-S6XbcG~ufmAKcsQy7Kq!(!-
+vnY+@lx!aKmT~b9@H>F7b#kspjPH{8H-
y7nlFc{JeGHoiMBfh4ZpP|oHk(^){m^ZL%|o_vOdss5w4sT3|1(Tj*Eu~GzjcS@^it_wy$Sy6n5Oc?hT{D!9B;Hu=hK>Zb+ffmv2
*SXM(Q^5cgb>HsYb0>C)=YC5W``1<|t3{k5Nw*UtlbH6~;?&^fqsn#^L)*`9<ZXfd+o8>XYK#y^mV)_5aiFs7-
sB#bu42&s<w`VXZc?c<T03Q$4G%A7Hx9-0iWcQyV7dz3XMBgte#Wj)iv=I(mrSIwQYbqJ-yNR^H^hP})x3H`?4ijaRmapZhsOtBf
<^IxanYwpz)ixX1SPvb{ZviRIBjX8*Eezsb|AFL^mFzCnM`KS|>JZ6nrXa%THy`%j5BdpxqXvvu0e*J-
<1r|nLaHkM<Z)OZw>{w4vj&x+y96I7|`Z}!A6^WlIk9|f!Arfx|#)8}&3BT@|D^Lg{R<1CK-K-
lcF+I{Mj#xwP18x;>^cDMiLt{+?QLTHxlZe(wY<C0ysXgA-ii+J~;Mse%zHt))E42GOd*eJqA_);<V;-
st6?_FXpM1D6n_#N^#<?DC@-
;07EC+O<;%ia9`liTj@_hOYCT(op%Je747?}!;vzIeW}1H(as>+xnQR^F{nQH$lvh?2Rk$~U#~_KU}2@n^+n9!YG}Qkt%&!kJ`R)
sxu_c`jK<4kuGd{Uu8mQ*|w$lv!#0#bGs*(egxmRul}wltyA&VO%S$4zB65bir~Lh1ES}+nzOjraF>MW%GScr;~+(JYZdRI6a)yG
J135XmV_9qM$WLPUN(aiIkcTwnm@V96gfF6m&JC2V0}J*!%p}=nGn-KhYX}VJ-TQwnd-FYcVyK)AB~pB-C^+rRDqjv-wdiZ*<eVv
Cz~qSejSYrx7x7@Qpa`>rZK!Q5$S#%t#i~OJ-
C(D`q{SrnDAq2D3W&EgB8w)l4BJ+wtkvbma6F(#Q>@`q)U)+L$_#(i7t<w&vdao>&nJFWb!$7FDRjxI6~Fz<&!SD_QJ5HFaiwWxS
)I%Dl^XrmorF54`*f%^KPK
"""


# ---------------------------------------------------------------------------
# LZ11 (3DS/CTX compressed stream) - compression side for CBMD's CGFX payload
# ---------------------------------------------------------------------------
def lz11_decompress(data: bytes, offset: int = 0):
    hdr = struct.unpack_from("<I", data, offset)[0]
    if (hdr & 0xFF) != 0x11:
        raise ValueError(f"not LZ11: {hdr:#x}")
    size = hdr >> 8
    p = offset + 4
    out = bytearray()
    while len(out) < size:
        flags = data[p]
        p += 1
        for bit in range(8):
            if len(out) >= size:
                break
            if flags & (0x80 >> bit):
                b0 = data[p]
                p += 1
                ind = b0 >> 4
                if ind == 0:
                    b1 = data[p]
                    b2 = data[p + 1]
                    p += 2
                    n = (((b0 & 0xF) << 4) | (b1 >> 4)) + 0x11
                    disp = (((b1 & 0xF) << 8) | b2) + 1
                elif ind == 1:
                    b1 = data[p]
                    b2 = data[p + 1]
                    b3 = data[p + 2]
                    p += 3
                    n = (((b0 & 0xF) << 12) | (b1 << 4) | (b2 >> 4)) + 0x111
                    disp = (((b2 & 0xF) << 8) | b3) + 1
                else:
                    b1 = data[p]
                    p += 1
                    n = ind + 1
                    disp = (((b0 & 0xF) << 8) | b1) + 1
                for _ in range(n):
                    out.append(out[-disp])
            else:
                out.append(data[p])
                p += 1
    return bytes(out), p


def _lz11_emit_ref(out: bytearray, length: int, disp: int) -> None:
    d = disp - 1  # LZ11 displacement is 12 bits (window 0x1000)
    if length <= 0x10:
        out.append(((length - 1) << 4) | ((d >> 8) & 0xF))
        out.append(d & 0xFF)
    elif length <= 0x110:
        v = length - 0x11
        out.append((v >> 4) & 0xF)
        out.append(((v & 0xF) << 4) | ((d >> 8) & 0xF))
        out.append(d & 0xFF)
    else:
        v = length - 0x111
        out.append(0x10 | ((v >> 12) & 0xF))
        out.append((v >> 4) & 0xFF)
        out.append(((v & 0xF) << 4) | ((d >> 8) & 0xF))
        out.append(d & 0xFF)


def lz11_compress(data: bytes) -> bytes:
    n = len(data)
    if n > 0xFFFFFF:
        raise ValueError("LZ11 payload too large")
    out = bytearray(struct.pack("<I", 0x11 | (n << 8)))
    table = {}
    p = 0
    while p < n:
        flag_pos = len(out)
        out.append(0)
        flags = 0
        for bit in range(8):
            if p >= n:
                break
            best_len = 0
            best_disp = 0
            if p + 3 <= n:
                cands = table.get(data[p:p + 3])
                if cands:
                    maxl = min(n - p, 0x1110)
                    tested = 0
                    for q in reversed(cands):
                        disp = p - q
                        if disp > 0x1000:
                            break
                        if best_len and data[q + best_len - 1] != data[p + best_len - 1]:
                            continue
                        l = 0
                        while l < maxl and data[q + l] == data[p + l]:
                            l += 1
                        if l > best_len:
                            best_len = l
                            best_disp = disp
                            if l == maxl:
                                break
                        tested += 1
                        if tested >= 64:
                            break
            if best_len >= 3:
                flags |= 0x80 >> bit
                _lz11_emit_ref(out, best_len, best_disp)
                for k in range(p, min(p + best_len, n - 2)):
                    table.setdefault(data[k:k + 3], []).append(k)
                p += best_len
            else:
                out.append(data[p])
                if p + 3 <= n:
                    table.setdefault(data[p:p + 3], []).append(p)
                p += 1
        out[flag_pos] = flags
    return bytes(out)


# ---------------------------------------------------------------------------
# Banner image composition (256x128, opaque near-black edges)
# ---------------------------------------------------------------------------
def _smooth_noise(width: int, height: int, grid_w: int, grid_h: int,
                  rng: np.random.Generator) -> np.ndarray:
    g = rng.random((grid_h + 1, grid_w + 1), dtype=np.float32)
    xs = np.linspace(0, grid_w, width, endpoint=False)
    ys = np.linspace(0, grid_h, height, endpoint=False)
    x0 = np.floor(xs).astype(int)
    y0 = np.floor(ys).astype(int)
    fx = (xs - x0).astype(np.float32)
    fy = (ys - y0).astype(np.float32)
    fx = fx * fx * (3 - 2 * fx)
    fy = fy * fy * (3 - 2 * fy)
    g00 = g[y0][:, x0]
    g10 = g[y0][:, x0 + 1]
    g01 = g[y0 + 1][:, x0]
    g11 = g[y0 + 1][:, x0 + 1]
    top = g00 * (1 - fx)[None, :] + g10 * fx[None, :]
    bot = g01 * (1 - fx)[None, :] + g11 * fx[None, :]
    return top * (1 - fy)[:, None] + bot * fy[:, None]


def _premultiplied_resize(img: Image.Image, size) -> Image.Image:
    arr = np.asarray(img.convert("RGBA"), np.float32)
    prem = arr.copy()
    prem[..., :3] *= prem[..., 3:4] / 255.0
    pm = Image.fromarray(np.clip(np.rint(prem), 0, 255).astype(np.uint8), "RGBA")
    pm = pm.resize(size, Image.Resampling.LANCZOS)
    pa = np.asarray(pm, np.float32)
    a = pa[..., 3:4] / 255.0
    rgb = np.where(a > 1e-4, pa[..., :3] / np.maximum(a, 1e-4), 0.0)
    return Image.fromarray(
        np.clip(np.rint(np.concatenate([rgb, pa[..., 3:4]], axis=-1)), 0, 255).astype(np.uint8),
        "RGBA")


def compose_banner(dragon: Image.Image, seed: int = 9300) -> Image.Image:
    W, H = BANNER_W, BANNER_H
    rng = np.random.default_rng(seed)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    cx, cy = (W - 1) / 2.0, (H - 1) / 2.0
    r = np.sqrt(((xx - cx) / (W * 0.50)) ** 2 + ((yy - cy) / (H * 0.58)) ** 2)

    # Deep slate-to-black radial backdrop.
    base_center = np.array([12.0, 15.0, 21.0], np.float32)
    base_edge = np.array([3.0, 4.0, 6.0], np.float32)
    t = np.clip(r, 0, 1) ** 1.6
    bg = base_center[None, None, :] * (1 - t[..., None]) + base_edge[None, None, :] * t[..., None]

    # Layered horizontal mist/smoke.
    n = (0.55 * _smooth_noise(W, H, 5, 3, rng) +
         0.28 * _smooth_noise(W, H, 10, 6, rng) +
         0.17 * _smooth_noise(W, H, 20, 12, rng))
    n = (n - n.min()) / max(1e-6, n.max() - n.min())
    smoke_mask = np.exp(-((xx - cx) / (W * 0.38)) ** 2 - ((yy - cy) / (H * 0.56)) ** 2)
    smoke_col = np.array([52.0, 70.0, 98.0], np.float32)
    bg += (n * smoke_mask)[..., None] * smoke_col[None, None, :] * 0.55

    # Warm ember glow behind the sigil.
    g1 = np.exp(-(((xx - cx) / 52.0) ** 2 + ((yy - (cy + 4)) / 34.0) ** 2))
    g2 = np.exp(-(((xx - cx) / 22.0) ** 2 + ((yy - (cy + 10)) / 20.0) ** 2))
    bg += g1[..., None] * np.array([92.0, 34.0, 10.0], np.float32)[None, None, :] * 0.55
    bg += g2[..., None] * np.array([120.0, 62.0, 22.0], np.float32)[None, None, :] * 0.28

    # Cold top rim light.
    gt = np.exp(-(((xx - cx) / 78.0) ** 2 + ((yy + 8) / 52.0) ** 2))
    bg += gt[..., None] * np.array([24.0, 32.0, 46.0], np.float32)[None, None, :] * 0.7

    # Vignette keeps the border near-black so it sits cleanly on Home Menu.
    vign = 0.42 + 0.58 * np.exp(-r ** 2 * 1.1)
    bg *= vign[..., None]

    # Embers, rendered at 2x and downsampled.
    E = 2
    emb = np.zeros((H * E, W * E, 3), np.float32)

    def dot(px: float, py: float, radius: float, color, strength: float) -> None:
        x0 = max(0, int(px - radius - 2))
        x1 = min(W * E, int(px + radius + 3))
        y0 = max(0, int(py - radius - 2))
        y1 = min(H * E, int(py + radius + 3))
        if x1 <= x0 or y1 <= y0:
            return
        gy, gx = np.mgrid[y0:y1, x0:x1].astype(np.float32)
        d2 = (gx - px) ** 2 + (gy - py) ** 2
        w = np.exp(-d2 / (2 * radius * radius)) * strength
        emb[y0:y1, x0:x1] += w[..., None] * np.asarray(color, np.float32)

    for _ in range(68):
        px = rng.normal(cx, 62)
        py = rng.normal(cy + 18, 36)
        if not (0 <= px < W and 0 <= py < H):
            continue
        if abs(px - cx) < 22 and 8 < py < 120 and rng.random() < 0.65:
            continue
        dot(px * E, py * E, rng.uniform(0.22, 0.72) * E,
            [255.0, rng.uniform(105, 185), rng.uniform(25, 70)], rng.uniform(0.25, 0.75))
    for _ in range(9):
        px = rng.uniform(8, W - 8)
        py = rng.uniform(4, H - 4)
        if abs(px - cx) < 24 and 10 < py < 118 and rng.random() < 0.7:
            continue
        dot(px * E, py * E, rng.uniform(0.35, 0.7) * E,
            [255.0, rng.uniform(175, 225), rng.uniform(70, 120)], rng.uniform(0.6, 1.1))

    emb_img = Image.fromarray(np.clip(emb, 0, 255).astype(np.uint8)).resize(
        (W, H), Image.Resampling.LANCZOS)
    emb_lo = np.asarray(emb_img, np.float32)
    bloom_img = Image.fromarray(np.clip(emb, 0, 255).astype(np.uint8)).filter(
        ImageFilter.GaussianBlur(3.2 * E)).resize((W, H), Image.Resampling.LANCZOS)
    bloom_lo = np.asarray(bloom_img, np.float32)
    bg = np.clip(bg + emb_lo * 0.9 + bloom_lo * 0.30, 0, 255)
    canvas = Image.fromarray(np.rint(bg).astype(np.uint8), "RGB").convert("RGBA")

    # Genuine logo render, cropped, flipped horizontally for the official emblem
    # orientation (same as title93.py), and resampled (premultiplied) to 122 px tall.
    dragon = dragon.crop(dragon.getchannel("A").getbbox()).transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    target_h = 122
    target_w = round(dragon.width * target_h / dragon.height)
    dragon_small = _premultiplied_resize(dragon, (target_w, target_h))
    arr = np.asarray(dragon_small, np.float32)
    # Subtle cool-top / warm-bottom colour grade, then light sharpening of RGB.
    gy = np.clip(np.linspace(0, 1, target_h, dtype=np.float32)[:, None, None], 0, 1)
    cold = np.array([0.96, 1.00, 1.08], np.float32)[None, None, :]
    warm = np.array([1.07, 0.99, 0.90], np.float32)[None, None, :]
    grade = cold * (1 - gy) + warm * gy
    graded = np.clip(arr[..., :3] * grade, 0, 255)
    r_, g_, b_, a_ = Image.fromarray(
        np.concatenate([graded, arr[..., 3:4]], axis=-1).astype(np.uint8), "RGBA").split()
    rgb_img = Image.merge("RGB", (r_, g_, b_)).filter(
        ImageFilter.UnsharpMask(radius=0.7, percent=70, threshold=2))
    dragon_small = Image.merge("RGBA", (*rgb_img.split(), a_))
    dx, dy = (W - target_w) // 2, (H - target_h) // 2
    alpha = dragon_small.getchannel("A")

    # Warm halo behind the emblem.
    halo_mask = Image.new("L", (W, H), 0)
    halo_mask.paste(alpha.point(lambda v: int(v * 0.55)), (dx, dy))
    halo_mask = halo_mask.filter(ImageFilter.GaussianBlur(4.5))
    halo_col = Image.new("RGBA", (W, H), (255, 145, 70, 0))
    halo_col.putalpha(halo_mask.point(lambda v: int(v * 0.50)))
    canvas = Image.alpha_composite(canvas, halo_col)

    # Contact shadow.
    shadow_mask = Image.new("L", (W, H), 0)
    shadow_mask.paste(alpha, (dx + 1, dy + 2))
    shadow_mask = shadow_mask.filter(ImageFilter.GaussianBlur(2.2))
    shadow = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    shadow.putalpha(shadow_mask.point(lambda v: int(v * 0.75)))
    canvas = Image.alpha_composite(canvas, shadow)

    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    layer.paste(dragon_small, (dx, dy))
    canvas = Image.alpha_composite(canvas, layer)

    # Soft screen bloom from the brightest metal highlights.
    lay = np.asarray(layer, np.float32)
    lum = lay[..., :3].max(axis=2)
    bright = np.clip((lum - 175.0) / 80.0, 0, 1) * (lay[..., 3] / 255.0)
    bimg = lay[..., :3] * bright[..., None]
    bl = Image.fromarray(np.clip(bimg, 0, 255).astype(np.uint8)).filter(
        ImageFilter.GaussianBlur(2.4))
    base = np.asarray(canvas.convert("RGB"), np.float32)
    bloom = np.asarray(bl, np.float32) * 0.35
    out = 255.0 - (255.0 - base) * (255.0 - np.clip(bloom, 0, 255)) / 255.0
    # Force fully opaque output (Home Menu banner sits on a black field).
    rgb = Image.fromarray(np.clip(np.rint(out), 0, 255).astype(np.uint8), "RGB")
    rgba = rgb.convert("RGBA")
    rgba.putalpha(255)
    return rgba


def quantize_rgba4444(img: Image.Image):
    """Serpentine Floyd-Steinberg quantisation to RGBA4444; returns (q4 rgb, preview)."""
    rgb = np.asarray(img.convert("RGB"), np.float32)
    h, w, _ = rgb.shape
    buf = rgb.copy()
    q = np.empty((h, w, 3), np.uint8)
    for y in range(h):
        step = 1 if (y & 1) == 0 else -1
        xs = range(w) if step == 1 else range(w - 1, -1, -1)
        for x in xs:
            old = buf[y, x]
            val = np.clip(np.floor(old / 17.0 + 0.5), 0, 15)
            q[y, x] = val.astype(np.uint8)
            err = old - val * 17.0
            for ddx, ddy, f in ((step, 0, 7 / 16), (-step, 1, 3 / 16), (0, 1, 5 / 16), (step, 1, 1 / 16)):
                nx, ny = x + ddx, y + ddy
                if 0 <= nx < w and 0 <= ny < h:
                    buf[ny, nx] += err * f
    preview = (q.astype(np.uint8) * 17).astype(np.uint8)
    return q, preview


def tile_rgba4444(q4: np.ndarray) -> bytes:
    """Pack 256x128 RGBA4444 RGB into 8x8 Morton tiles (3DS texture layout)."""
    h, w, _ = q4.shape
    ys, xs = np.mgrid[0:h, 0:w]
    inner = ((xs & 1) | ((ys & 1) << 1) | ((xs & 2) << 1) | ((ys & 2) << 2) |
             ((xs & 4) << 2) | ((ys & 4) << 3))
    tile = ((ys >> 3) * (w >> 3) + (xs >> 3)) << 6
    idx = (tile + inner).reshape(-1)
    u16 = ((q4[..., 0].astype(np.uint16) << 12) |
           (q4[..., 1].astype(np.uint16) << 8) |
           (q4[..., 2].astype(np.uint16) << 4) | 0xF)
    out = np.zeros(w * h, dtype="<u2")
    out[idx] = u16.reshape(-1)
    return out.tobytes()


def cgfx_from_tiles(tiles: bytes) -> bytes:
    header = zlib.decompress(base64.b85decode("".join(_CGFX_HEADER_B85.split())))
    if len(header) != CGFX_TEX_OFFSET:
        raise ValueError(f"bad embedded CGFX header length {len(header)}")
    if len(tiles) != 0x10000:
        raise ValueError(f"bad tile payload length {len(tiles)}")
    cgfx = header + tiles
    if len(cgfx) != CGFX_SIZE or struct.unpack_from("<I", cgfx, 0x0C)[0] != CGFX_SIZE:
        raise ValueError("CGFX size mismatch")
    return cgfx


# ---------------------------------------------------------------------------
# BCWAV (CWAV) PCM16 builder - mirrors bannertool 3ds/cwav.cpp layout
# ---------------------------------------------------------------------------
def build_cwav(interleaved: bytes, channels: int, sample_rate: int, bits: int = 16,
               loop: bool = False, loop_start: int = 0, loop_end: Optional[int] = None) -> bytes:
    bps = bits // 8
    frame_bytes = channels * bps
    if len(interleaved) % frame_bytes:
        raise ValueError("PCM length is not a whole number of frames")
    frames = len(interleaved) // frame_bytes
    if loop_end is None:
        loop_end = frames
    header_size = 0x40
    info_size = (0x20 + channels * (8 + 20) + 0x1F) & ~0x1F
    data_size = 0x20 + len(interleaved)
    total = header_size + info_size + data_size
    out = bytearray(total)

    def put(off: int, fmt: str, *vals) -> None:
        struct.pack_into(fmt, out, off, *vals)

    out[0:4] = b"CWAV"
    put(0x04, "<H", 0xFEFF)
    put(0x06, "<H", header_size)
    put(0x08, "<I", 0x02010000)
    put(0x0C, "<I", total)
    put(0x10, "<H", 2)
    put(0x12, "<H", 0)
    put(0x14, "<HHI", 0x7000, 0, header_size)
    put(0x1C, "<I", info_size)
    put(0x20, "<HHI", 0x7001, 0, header_size + info_size)
    put(0x28, "<I", data_size)

    info = header_size
    out[info:info + 4] = b"INFO"
    put(info + 0x04, "<I", info_size)
    put(info + 0x08, "<B", 1 if bits == 16 else 0)
    put(info + 0x09, "<B", 1 if loop else 0)
    put(info + 0x0A, "<H", 0)
    put(info + 0x0C, "<I", sample_rate)
    put(info + 0x10, "<I", loop_start)
    put(info + 0x14, "<I", loop_end)
    put(info + 0x18, "<I", 0)
    put(info + 0x1C, "<I", channels)
    for c in range(channels):
        put(info + 0x20 + c * 8, "<HHI", 0x7100, 0, 4 + channels * 8 + c * 20)
        ci = info + 0x20 + channels * 8 + c * 20
        put(ci, "<HHI", 0x1F00, 0, 0x18 + c * (len(interleaved) // channels))
        put(ci + 8, "<HHI", 0, 0, 0xFFFFFFFF)
        put(ci + 16, "<I", 0)

    data = header_size + info_size
    out[data:data + 4] = b"DATA"
    put(data + 0x04, "<I", data_size)
    # De-interleave to planar channel blocks (each sample is bps bytes).
    samples = np.frombuffer(interleaved, dtype="<i2" if bits == 16 else np.uint8)
    if bits == 16:
        planar = samples.reshape(frames, channels)
        for c in range(channels):
            chunk = planar[:, c].astype("<i2").tobytes()
            start = data + 0x20 + c * (len(interleaved) // channels)
            out[start:start + len(chunk)] = chunk
    else:
        for c in range(channels):
            chunk = bytes(interleaved[i + c] for i in range(0, len(interleaved), channels))
            start = data + 0x20 + c * (len(interleaved) // channels)
            out[start:start + len(chunk)] = chunk
    return bytes(out)


def parse_cwav(wav: bytes):
    """Small independent reader for validation of generated CWAV files."""
    if wav[:4] != b"CWAV":
        raise ValueError("not CWAV")
    hdr_size, version, total, blocks = struct.unpack_from("<HIIH", wav, 6)
    if version != 0x02010000 or total != len(wav) or blocks != 2:
        raise ValueError("bad CWAV header")
    info_t, _, info_off, info_size = struct.unpack_from("<HHII", wav, 0x14)
    data_t, _, data_off, data_size = struct.unpack_from("<HHII", wav, 0x20)
    if (info_t, data_t) != (0x7000, 0x7001) or wav[info_off:info_off + 4] != b"INFO":
        raise ValueError("bad CWAV blocks")
    if wav[data_off:data_off + 4] != b"DATA":
        raise ValueError("bad CWAV data block")
    enc, loop, _pad, sr, loop_start, loop_end = struct.unpack_from("<BBHIII", wav, info_off + 8)
    channels = struct.unpack_from("<I", wav, info_off + 0x1C)[0]
    chans = []
    for c in range(channels):
        ref_type, _, ref_off = struct.unpack_from("<HHI", wav, info_off + 0x20 + c * 8)
        ci = info_off + 0x1C + ref_off
        st, _, soff = struct.unpack_from("<HHI", wav, ci)
        if (ref_type, st) != (0x7100, 0x1F00):
            raise ValueError("bad CWAV channel refs")
        start = data_off + 8 + soff
        size = loop_end * (2 if enc == 1 else 1)
        chans.append(wav[start:start + size])
    return dict(encoding=enc, loop=loop, sample_rate=sr, loop_start=loop_start,
                loop_end=loop_end, channels=channels, data_size=data_size,
                channel_data=chans, total=total, info_size=info_size,
                data_off=data_off)


def load_levelup_clip(data_dir: Path, start_s: float, seconds: float):
    arc = td.BsaArchive(data_dir / "Skyrim - Sounds.bsa")
    try:
        raw = arc.read(AUDIO_PATH)
    finally:
        arc.close()
    with wave.open(io.BytesIO(raw), "rb") as wf:
        ch, sw, sr, nf = wf.getnchannels(), wf.getsampwidth(), wf.getframerate(), wf.getnframes()
        if (ch, sw, sr) != (2, 2, 44100):
            raise ValueError(f"unexpected source WAV format: {ch}ch {sw * 8}bit {sr}Hz")
        pcm = wf.readframes(nf)
    frames_total = len(pcm) // (ch * sw)
    start = int(round(start_s * sr))
    count = int(round(seconds * sr))
    if count > 3 * sr:
        raise ValueError("CBMD BCWAV must be <= 3 seconds")
    if start < 0 or start + count > frames_total:
        raise ValueError(f"clip window {start_s}..{start_s + seconds} outside {frames_total / sr:.2f} s")
    pcm16 = np.frombuffer(pcm, dtype="<i2").reshape(frames_total, ch)
    clip = pcm16[start:start + count].astype(np.float32)

    # Short cosine fades so the cut is click-free.
    fade_in = int(0.015 * sr)
    fade_out = int(0.350 * sr)
    if fade_in:
        clip[:fade_in] *= (0.5 - 0.5 * np.cos(np.linspace(0, math.pi, fade_in, dtype=np.float32)))[:, None]
    if fade_out:
        clip[-fade_out:] *= (0.5 + 0.5 * np.cos(np.linspace(0, math.pi, fade_out, dtype=np.float32)))[:, None]
    out16 = np.clip(np.rint(clip), -32768, 32767).astype("<i2")
    interleaved = out16.tobytes()
    buf = io.BytesIO()
    with wave.open(buf, "wb") as wf_out:
        wf_out.setnchannels(2)
        wf_out.setsampwidth(2)
        wf_out.setframerate(sr)
        wf_out.writeframes(interleaved)
    info = dict(source_raw=raw, source_frames=frames_total, source_rate=sr,
                source_duration=frames_total / sr, start=start, frames=count,
                rate=sr, duration=count / sr, clip_wav=buf.getvalue(),
                interleaved=interleaved)
    return info


# ---------------------------------------------------------------------------
# CBMD assembly
# ---------------------------------------------------------------------------
def build_cbmd(cgfx: bytes, cwav: bytes) -> bytes:
    compressed = lz11_compress(cgfx)
    body_end = 0x88 + len(compressed)
    cwav_off = (body_end + 0xF) & ~0xF
    hdr = bytearray(0x88)
    hdr[0:4] = b"CBMD"
    struct.pack_into("<I", hdr, 0x08, 0x88)  # common CGFX offset
    struct.pack_into("<I", hdr, 0x84, cwav_off)
    out = bytes(hdr) + compressed + bytes(cwav_off - body_end) + cwav
    # Sanity: CBMD parses back to our exact CGFX and CWAV.
    off = struct.unpack_from("<I", out, 0x08)[0]
    dec, _ = lz11_decompress(out, off)
    if dec != cgfx:
        raise ValueError("CBMD CGFX round-trip failed")
    if out[cwav_off:] != cwav:
        raise ValueError("CBMD BWAV mismatch")
    return out


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def render_dragon_source(data_dir: Path, height: int, ssaa: int) -> Image.Image:
    data = td.SkyrimData(data_dir)
    mesh = td.load_logo_mesh(data, None)  # BSA NIF only; never touches Azahar/SD
    mat = mesh.material
    diffuse, _, _ = td.load_texture(data, mat.diffuse_path, "diffuse")
    normal = None
    if mat.normal_path:
        normal, _, _ = td.load_texture(data, mat.normal_path, "normal")
    return td.render_mesh(mesh, diffuse, normal, height=height, ssaa=ssaa)


def main(argv: Optional[Sequence[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--data", type=Path, default=Path(os.environ.get("SKYRIM_DATA", str(DEFAULT_DATA))))
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--dragon", type=Path, default=None,
                    help="pre-rendered genuine dragon RGBA PNG (skips mesh render)")
    ap.add_argument("--height", type=int, default=1024, help="dragon render height")
    ap.add_argument("--ssaa", type=int, default=3, help="dragon render supersampling")
    ap.add_argument("--audio-start", type=float, default=1.90, help="clip start in seconds")
    ap.add_argument("--audio-seconds", type=float, default=2.95, help="clip length (<= 3.0)")
    args = ap.parse_args(argv)

    out_dir: Path = args.out
    out_dir.mkdir(parents=True, exist_ok=True)
    data_dir: Path = args.data

    # 1) Genuine dragon render.
    if args.dragon is not None:
        dragon_img = Image.open(args.dragon).convert("RGBA")
        dragon_src = args.dragon.read_bytes()
        dragon_origin = str(args.dragon)
    else:
        dragon_img = render_dragon_source(data_dir, args.height, args.ssaa)
        dragon_src = None
        dragon_origin = "rendered from Skyrim - Meshes.bsa logo.nif + Textures.bsa"
    dragon_path = out_dir / "dragon_source.png"
    if dragon_src is None:
        dragon_img.save(dragon_path, "PNG", optimize=True)
        dragon_src = dragon_path.read_bytes()
    elif dragon_path.resolve() != args.dragon.resolve():
        dragon_img.save(dragon_path, "PNG", optimize=True)

    # 2) Compose 256x128 banner and quantise to RGBA4444 tiles.
    banner = compose_banner(dragon_img)
    banner_preview_path = out_dir / "banner_preview.png"
    banner.save(banner_preview_path, "PNG", optimize=True)
    q4, q432 = quantize_rgba4444(banner)
    q4_img = Image.fromarray(q432, "RGB")
    q4_img_path = out_dir / "banner_4444.png"
    q4_img.save(q4_img_path, "PNG", optimize=True)
    tiles = tile_rgba4444(q4)
    cgfx = cgfx_from_tiles(tiles)
    cgfx_path = out_dir / "banner.cgfx"
    cgfx_path.write_bytes(cgfx)

    # 3) Level-up sound -> clip -> BCWAV.
    clip = load_levelup_clip(data_dir, args.audio_start, args.audio_seconds)
    (out_dir / "ui_levelup_banner_clip.wav").write_bytes(clip["clip_wav"])
    cwav = build_cwav(clip["interleaved"], channels=2, sample_rate=clip["rate"],
                      bits=16, loop=False, loop_start=0, loop_end=clip["frames"])
    parsed = parse_cwav(cwav)
    if (parsed["channels"], parsed["sample_rate"], parsed["loop"], parsed["loop_end"]) != (
            2, clip["rate"], 0, clip["frames"]):
        raise ValueError("generated BCWAV failed validation")
    plan = np.frombuffer(clip["interleaved"], dtype="<i2").reshape(clip["frames"], 2)
    for c in range(2):
        got = np.frombuffer(parsed["channel_data"][c], dtype="<i2")
        if not np.array_equal(got, plan[:, c]):
            raise ValueError("BCWAV channel data mismatch")
    cwav_path = out_dir / "banner_sound.cwav"
    cwav_path.write_bytes(cwav)

    # 4) CBMD assembly.
    bnr = build_cbmd(cgfx, cwav)
    bnr_path = out_dir / "banner.bnr"
    bnr_path.write_bytes(bnr)

    # 5) Report.
    lines = [
        "OpenSK93 3DS Home Menu banner assets",
        "=====================================",
        "",
        "banner.bnr",
        f"  path: {bnr_path}",
        f"  size: {len(bnr)} bytes (0x{len(bnr):x})",
        f"  sha256: {sha256(bnr)}",
        f"  format: CBMD; CGFX LZ11 @0x88 ({len(lz11_compress(cgfx))} bytes), "
        f"BCWAV @0x{struct.unpack_from('<I', bnr, 0x84)[0]:x} ({len(cwav)} bytes)",
        "  CGFX: 256x128 RGBA4444 texture, 8x8 Morton tiles, bannertool static banner model",
        f"  sound: BCWAV (CWAV) PCM16, {clip['rate']} Hz, 2 channels, "
        f"{clip['frames']} frames = {clip['duration']:.3f} s, loop=0",
        "",
        "Image",
        f"  preview (full colour): {banner_preview_path} {banner_preview_path.stat().st_size} bytes "
        f"sha256 {sha256(banner_preview_path.read_bytes())}",
        f"  preview (RGBA4444): {q4_img_path} {q4_img_path.stat().st_size} bytes "
        f"sha256 {sha256(q4_img_path.read_bytes())}",
        f"  dragon source: {dragon_origin}; {dragon_img.width}x{dragon_img.height} RGBA "
        f"(saved {dragon_path}, sha256 {sha256(dragon_path.read_bytes())})",
        f"  CGFX payload: {cgfx_path} {len(cgfx)} bytes sha256 {sha256(cgfx)}",
        "",
        "Sound",
        f"  source: Skyrim - Sounds.bsa :: {AUDIO_PATH} "
        f"({len(clip['source_raw'])} bytes, {clip['source_frames']} frames, "
        f"{clip['source_rate']} Hz stereo PCM16 = {clip['source_duration']:.3f} s)",
        f"  clip window: {args.audio_start:.2f}..{args.audio_start + args.audio_seconds:.2f} s "
        f"({clip['frames']} frames at {clip['rate']} Hz), 15 ms fade-in, 350 ms fade-out",
        f"  clip WAV: {out_dir / 'ui_levelup_banner_clip.wav'} "
        f"sha256 {sha256((out_dir / 'ui_levelup_banner_clip.wav').read_bytes())}",
        f"  BCWAV: {cwav_path} {len(cwav)} bytes sha256 {sha256(cwav)}",
        "",
        f"Regenerate: python engine/app/ctr/banner93.py --data \"{data_dir}\" --out \"{out_dir}\"",
    ]
    report_path = out_dir / "banner93_report.txt"
    report = "\n".join(lines) + "\n"
    report_path.write_text(report, encoding="utf-8")
    print(report, end="")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001
        td.log(f"banner93: error: {exc}")
        sys.exit(1)
