"""Convert shop51 and temple51 Azahar captures to PNG, require >300 unique colors each and >10000 pixels different from clear sky RGB 147 186 213."""
import os
from pathlib import Path

from PIL import Image

W, H = 400, 240
SKY = (147, 186, 213)
root = Path(__file__).resolve().parents[3]
sd = Path(os.environ['APPDATA']) / 'Azahar' / 'sdmc'
out = root / 'build' / 'ctr-shared'

for name in ('shop51', 'temple51'):
    raw = sd / f'{name}.bgr'
    data = raw.read_bytes()
    assert len(data) == W * H * 3, f'{raw}: expected {W * H * 3} bytes, got {len(data)}'
    im = Image.frombytes('RGB', (W, H), data, 'raw', 'BGR')
    png = out / f'{name}.png'
    im.save(png)
    colors = im.getcolors(maxcolors=W * H)
    unique = len(colors) if colors is not None else W * H
    print(f'{name}: {unique} unique colors, wrote {png}')
    assert unique > 300, f'{name}: only {unique} unique colors, need >300'
    px = im.tobytes()
    different = sum(1 for i in range(0, len(px), 3) if px[i:i + 3] != bytes(SKY))
    print(f'{name}: {different} pixels different from clear sky {SKY}')
    assert different > 10000, f'{name}: only {different} pixels differ from clear sky, need >10000'

print('OK: shop51 and temple51 each have >300 unique colors and >10000 pixels different from clear sky')
