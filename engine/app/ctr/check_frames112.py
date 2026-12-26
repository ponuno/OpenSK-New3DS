"""Compare five LAND paths on the same captured cart frame."""
from pathlib import Path
import sys
import numpy as np
from PIL import Image

root = Path(sys.argv[1])
frames = {}
for tag in ('full', 'indices', 'short', 'both', 'repeat'):
    path = root / f'grid112-{tag}.bgr'
    frame = np.fromfile(path, dtype=np.uint8).reshape(240,800,3)[:,:,::-1]
    Image.fromarray(frame).save(path.with_suffix('.png'))
    frames[tag] = frame[20:].astype(np.int16)
    diff = np.abs(frames[tag]-frames['full'])
    print(tag, 'mean', round(diff.mean(),5), 'max', diff.max(), 'pixels >=16', (diff.max(axis=2)>=16).sum())
for a,b in [('full','repeat'),('full','indices'),('short','both')]:
    if not np.array_equal(frames[a],frames[b]):
        raise SystemExit(f'Unexpected mismatch: {a} vs {b}')
