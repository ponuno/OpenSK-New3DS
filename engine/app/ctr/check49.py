"""Convert land49 Azahar captures to PNG and require a visible change from land48."""
import os
from pathlib import Path

from PIL import Image

W, H = 400, 240
root = Path(__file__).resolve().parents[3]
sd = Path(os.environ['APPDATA']) / 'Azahar' / 'sdmc'
out = root / 'build' / 'ctr-shared'

for s in ('a', 'b'):
    raw = sd / f'land49{s}.bgr'
    data = raw.read_bytes()
    assert len(data) == W * H * 3, f'{raw}: expected {W * H * 3} bytes, got {len(data)}'
    im = Image.frombytes('RGB', (W, H), data, 'raw', 'BGR')
    png = out / f'land49{s}.png'
    im.save(png)
    prev = Image.open(out / f'land48{s}.png').convert('RGB')
    a, b = im.tobytes(), prev.tobytes()
    changed = 0
    grey_to_nongrey = 0
    for i in range(0, len(a), 3):
        pa, pb = a[i:i + 3], b[i:i + 3]
        if pa != pb:
            changed += 1
            r, g, bl = pb[0], pb[1], pb[2]
            if max(r, g, bl) - min(r, g, bl) <= 2:
                ra, ga, ba = pa[0], pa[1], pa[2]
                if max(ra, ga, ba) - min(ra, ga, ba) > 2:
                    grey_to_nongrey += 1
    print(f'land49{s}: {changed} changed pixels vs land48{s}, {grey_to_nongrey} grey->non-grey, wrote {png}')
    assert changed > 5000, f'land49{s}: only {changed} changed pixels, need >5000'
    assert grey_to_nongrey > 3000, f'land49{s}: only {grey_to_nongrey} grey->non-grey pixels, need >3000'
print('OK: both land49 captures differ from land48 by >5000 pixels and >3000 grey->non-grey')
