"""Compare two Tamriel viewpoints with and without Point GS on the same CIA."""
import re
import sys
from pathlib import Path

import numpy as np
from PIL import Image


def captures(root, mode):
    folder = root / ('Grass-' + mode)
    log = (folder / 'run.log').read_text(encoding='utf-8')
    if not all(token in log for token in ('CTR95 Grass PASS', 'empty 0 IO errors 0',
                                          'CTR93 exit graphics released')):
        raise ValueError(f'{mode}: incomplete run')
    peak, expanded, stored = map(int, re.search(
        r'CTR136 grass peak (\d+) bytes .* expanded (\d+) stored (\d+)', log).groups())
    built, submitted, draws, passes, maximum = map(int, re.search(
        r'CTR138 end built (\d+) submitted (\d+) draws (\d+) passes (\d+) peak (\d+)', log).groups())
    active = '7' in mode or '8' in mode
    if active != (stored < expanded) or active != bool(submitted) or not (
            maximum <= submitted and passes <= draws <= submitted):
        raise ValueError(f'{mode}: inconsistent storage or submission')
    types = {int(t) for t, n in re.findall(r'CTR136 type (\d+) instances \d+ compact (\d+)', log) if int(n)}
    if '7' in mode and types != {17}:
        raise ValueError(f'{mode}: expected only type 17, got {types}')
    print(f'{mode}: peak {peak}, built {built}, bytes {expanded} -> {stored}, '
          f'{submitted} points in {draws} draws, types {sorted(types)}')
    for i in range(2):
        pixels = np.fromfile(folder / f'meadow138-{i}.bgr', np.uint8).reshape(240, -1, 3)
        if pixels.shape[1] not in (400, 800) or pixels[40:].std() < 5:
            raise ValueError(f'{mode}: bad capture {i}')
        yield pixels[:, :, ::-1]


def compare(root, modes):
    sheet = Image.new('RGB', (400*len(modes), 480))
    for col, mode in enumerate(modes):
        images = list(captures(root, mode))
        if not col:
            baseline = images
        for i, image in enumerate(images):
            sheet.paste(Image.fromarray(image).resize((400, 240)), (400*col, 240*i))
            delta = abs(image[20:].astype(np.int16)-baseline[i][20:])
            print(f'  view {i}: mean {delta.mean():.3f}, pixels >=16: {(delta.max(axis=2)>=16).sum()}')
    sheet.save(root / 'meadows138.png')


if __name__ == '__main__':
    compare(Path(sys.argv[1]), sys.argv[2:])
