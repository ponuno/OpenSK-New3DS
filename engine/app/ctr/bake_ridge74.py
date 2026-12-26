"""Bake strata stone detail into the far ridge colour map (PICA200 single texture)."""
from pathlib import Path
import numpy as np

root = Path(__file__).resolve().parents[3]
src = root / 'build' / 'river' / 'world29'
out = root / 'build' / 'ctr-shared'
out.mkdir(parents=True, exist_ok=True)

def morton(w, h):
    y, x = np.indices((h, w))
    spread = np.array([0, 1, 4, 5, 16, 17, 20, 21])
    return (y // 8 * (w // 8) + x // 8) * 64 + spread[x % 8] + 2 * spread[y % 8]

def decode(path, w, h):
    raw = np.fromfile(path, dtype='<u2')
    assert raw.size == w * h
    p = raw[morton(w, h)]
    r = ((p >> 11) & 31) * (255.0 / 31)
    g = ((p >> 5) & 63) * (255.0 / 63)
    b = (p & 31) * (255.0 / 31)
    return np.stack([r, g, b], axis=2)

ridge = decode(src / 'ridge29.bin', 1024, 1024)
strata = decode(src / 'strata29.bin', 256, 256)
factor = np.tile(strata, (4, 4, 1)) / 127.5
combined = np.clip(ridge * factor, 0, 255)
r = np.rint(combined[:, :, 0] * 31 / 255).astype('<u2')
g = np.rint(combined[:, :, 1] * 63 / 255).astype('<u2')
b = np.rint(combined[:, :, 2] * 31 / 255).astype('<u2')
packed = (r << 11) | (g << 5) | b
raw = np.empty(1024 * 1024, dtype='<u2')
raw[morton(1024, 1024)] = packed
(raw.astype('<u2')).tofile(out / 'ridge74.bin')
print('ridge74.bin', (out / 'ridge74.bin').stat().st_size,
      'mean before', ridge.mean((0,1)).round(1), 'after', combined.mean((0,1)).round(1))
