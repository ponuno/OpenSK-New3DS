"""Check the OpenSK57 Azahar log: require the five 'CTR57 play' stage lines, a 'CTR57 profile' line, empty 0 and no IO errors >0. Convert walk57, lucan57 and return57 BGR captures to PNG under build/ctr-shared and report MAE vs walk56, lucan56 and return56.png."""
import os
import re
from pathlib import Path

from PIL import Image

W, H = 400, 240
root = Path(__file__).resolve().parents[3]
sd = Path(os.environ['APPDATA']) / 'Azahar' / 'sdmc'
out = root / 'build' / 'ctr-shared'

log = sd / 'OpenSK57.txt'

text = log.read_text(encoding='utf-8', errors='replace')
assert text.strip(), f'{log}: empty log'

for stage in ('move', 'talk', 'enter', 'exit', 'end'):
    needle = f'CTR57 play {stage}'
    assert needle in text, f'{log}: missing {needle!r}'
    print(f'{needle}: present')

needle = 'CTR57 profile'
assert needle in text, f'{log}: missing {needle!r}'
print(f'{needle}: present')

counts = [int(n) for n in re.findall(r'IO errors (\d+)', text)]
assert counts, f'{log}: no IO errors report found'
bad = [n for n in counts if n > 0]
assert not bad, f'{log}: IO errors >0 reported: {bad}'
print(f'IO errors: {len(counts)} report(s), all 0')

empties = [int(n) for n in re.findall(r'empty (\d+) IO errors', text)]
assert empties, f'{log}: no empty report found'
bad = [n for n in empties if n > 0]
assert not bad, f'{log}: empty >0 reported: {bad}'
print(f'empty: {len(empties)} report(s), all 0')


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


for name in ('walk57', 'lucan57', 'return57'):
    im = load_bgr(sd / f'{name}.bgr')
    png = out / f'{name}.png'
    im.save(png)
    print(f'{name}: wrote {png}')

    prev_name = name.replace('57', '56')
    prev = Image.open(out / f'{prev_name}.png').convert('RGB')
    r, g, bl, all_ch = mean_abs_diff(im, prev)
    print(f'{name} vs {prev_name}: MAE R {r:.2f} G {g:.2f} B {bl:.2f} RGB {all_ch:.2f}')

print('OK: CTR57 log validated; walk57, lucan57 and return57 written as PNG, MAE vs the 56 captures reported above')
