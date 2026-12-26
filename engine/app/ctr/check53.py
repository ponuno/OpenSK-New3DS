"""Convert land53a,b,c, shop53 and temple53 Azahar captures to PNG, require >300 unique colors each and report RGB mean absolute differences vs build/ctr-shared land52a,b,c.png, shop52.png and temple52.png."""
import os
from pathlib import Path

from PIL import Image

W, H = 400, 240
root = Path(__file__).resolve().parents[3]
sd = Path(os.environ['APPDATA']) / 'Azahar' / 'sdmc'
out = root / 'build' / 'ctr-shared'


def load_bgr(raw):
    data = raw.read_bytes()
    assert len(data) == W * H * 3, f'{raw}: expected {W * H * 3} bytes, got {len(data)}'
    return Image.frombytes('RGB', (W, H), data, 'raw', 'BGR')


def mean_abs_diff(a, b):
    pa, pb = a.tobytes(), b.tobytes()
    sums = [0, 0, 0]
    for i in range(0, len(pa), 3):
        sums[0] += abs(pa[i] - pb[i])
        sums[1] += abs(pa[i + 1] - pb[i + 1])
        sums[2] += abs(pa[i + 2] - pb[i + 2])
    n = W * H
    r, g, bl = (s / n for s in sums)
    return r, g, bl, (r + g + bl) / 3


for name in ('land53a', 'land53b', 'land53c', 'shop53', 'temple53'):
    im = load_bgr(sd / f'{name}.bgr')
    png = out / f'{name}.png'
    im.save(png)
    colors = im.getcolors(maxcolors=W * H)
    unique = len(colors) if colors is not None else W * H
    print(f'{name}: {unique} unique colors, wrote {png}')
    assert unique > 300, f'{name}: only {unique} unique colors, need >300'

    prev_name = name.replace('53', '52')
    prev = Image.open(out / f'{prev_name}.png').convert('RGB')
    r, g, bl, all_ch = mean_abs_diff(im, prev)
    print(f'{name} vs {prev_name}: mean abs diff R {r:.2f} G {g:.2f} B {bl:.2f} RGB {all_ch:.2f}')

print('OK: all five captures have >300 unique colors; mean absolute differences reported above')
