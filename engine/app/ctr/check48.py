"""Convert land48 Azahar captures to PNG and require a visible change from land47."""
import os
from pathlib import Path

from PIL import Image

W, H = 400, 240
root = Path(__file__).resolve().parents[3]
sd = Path(os.environ['APPDATA']) / 'Azahar' / 'sdmc'
out = root / 'build' / 'ctr-shared'

for s in ('a', 'b'):
    raw = sd / f'land48{s}.bgr'
    data = raw.read_bytes()
    assert len(data) == W * H * 3, f'{raw}: expected {W * H * 3} bytes, got {len(data)}'
    im = Image.frombytes('RGB', (W, H), data, 'raw', 'BGR')
    png = out / f'land48{s}.png'
    im.save(png)
    prev = Image.open(out / f'land47{s}.png').convert('RGB')
    a, b = im.tobytes(), prev.tobytes()
    changed = sum(1 for i in range(0, len(a), 3) if a[i:i + 3] != b[i:i + 3])
    print(f'land48{s}: {changed} changed pixels vs land47{s}, wrote {png}')
    assert changed > 1000, f'land48{s}: only {changed} changed pixels, need >1000'
print('OK: both land48 captures differ from land47 by more than 1000 pixels')
