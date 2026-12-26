"""Convert land50 Azahar captures to PNG, require >500 unique colors each and a visible change from a to c."""
import os
from pathlib import Path

from PIL import Image

W, H = 400, 240
root = Path(__file__).resolve().parents[3]
sd = Path(os.environ['APPDATA']) / 'Azahar' / 'sdmc'
out = root / 'build' / 'ctr-shared'

images = {}
for s in ('a', 'b', 'c'):
    raw = sd / f'land50{s}.bgr'
    data = raw.read_bytes()
    assert len(data) == W * H * 3, f'{raw}: expected {W * H * 3} bytes, got {len(data)}'
    im = Image.frombytes('RGB', (W, H), data, 'raw', 'BGR')
    png = out / f'land50{s}.png'
    im.save(png)
    colors = im.getcolors(maxcolors=W * H)
    unique = len(colors) if colors is not None else W * H
    print(f'land50{s}: {unique} unique colors, wrote {png}')
    assert unique > 500, f'land50{s}: only {unique} unique colors, need >500'
    images[s] = im

a, c = images['a'].tobytes(), images['c'].tobytes()
changed = sum(1 for i in range(0, len(a), 3) if a[i:i + 3] != c[i:i + 3])
print(f'land50c vs land50a: {changed} changed pixels')
assert changed > 500, f'land50c vs land50a: only {changed} changed pixels, need >500'
print('OK: all three land50 captures have >500 unique colors and c differs from a by >500 pixels')
