"""Check building coverage independently from the corrected LAND opacity."""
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
    n = a.width * a.height
    r, g, bl = (s / n for s in sums)
    return r, g, bl, (r + g + bl) / 3


for name in ('land54a', 'land54b', 'land54c', 'shop54', 'temple54'):
    im = load_bgr(sd / f'{name}.bgr')
    png = out / f'{name}.png'
    im.save(png)
    colors = im.getcolors(maxcolors=W * H)
    unique = len(colors) if colors is not None else W * H
    print(f'{name}: {unique} unique colors, wrote {png}')
    assert unique > 300, f'{name}: only {unique} unique colors, need >300'

    prev_name = name.replace('54', '52')
    prev = Image.open(out / f'{prev_name}.png').convert('RGB')
    r, g, bl, all_ch = mean_abs_diff(im, prev)
    print(f'{name} vs {prev_name}: mean abs diff R {r:.2f} G {g:.2f} B {bl:.2f} RGB {all_ch:.2f}')
    if name == 'land54a':
        for box in ((0, 0, 110, 142), (335, 40, 400, 140)):
            # Exclude old blue background bleeding through transparent surfaces.
            pairs = [(a,b) for a,b in zip(im.crop(box).get_flattened_data(),
                                          prev.crop(box).get_flattened_data()) if b[2] <= b[0]+3]
            assert len(pairs) > 3000
            err = sum(abs(x-y) for a,b in pairs for x,y in zip(a,b))/(3*len(pairs))
            print('facade', box, 'MAE', err)
            assert err < 10
    if name == 'land54b':
        from PIL import ImageStat
        rgb = ImageStat.Stat(im.crop((0,195,120,240))).mean
        assert rgb[0] > rgb[2] and max(rgb) < 80, rgb

print('OK: five captures, both facades and opaque ground')
