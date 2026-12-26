"""Convert land52a,b,c, shop52 and temple52 Azahar captures to PNG, require >300 unique colors each and report RGB mean absolute differences vs land51a,b,c.bgr and build/ctr-shared shop51.png/temple51.png."""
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


for name in ('land52a', 'land52b', 'land52c', 'shop52', 'temple52'):
    im = load_bgr(sd / f'{name}.bgr')
    png = out / f'{name}.png'
    im.save(png)
    colors = im.getcolors(maxcolors=W * H)
    unique = len(colors) if colors is not None else W * H
    print(f'{name}: {unique} unique colors, wrote {png}')
    assert unique > 300, f'{name}: only {unique} unique colors, need >300'

    if name.startswith('land'):
        prev = load_bgr(sd / f'{name.replace("52", "51")}.bgr')
    else:
        prev = Image.open(out / f'{name.replace("52", "51")}.png').convert('RGB')
    r, g, bl, all_ch = mean_abs_diff(im, prev)
    print(f'{name} vs {name.replace("52", "51")}: mean abs diff R {r:.2f} G {g:.2f} B {bl:.2f} RGB {all_ch:.2f}')

print('OK: all five captures have >300 unique colors; mean absolute differences reported above')
