"""Compare CartDSP snapshots and work counters against a reference run of the same build."""
from pathlib import Path
import re

import numpy as np


def cart(root, mode):
    folder = root / ('Cart-' + mode)
    text = (folder / 'run.log').read_text(encoding='utf-8')
    if 'CTR93 exit graphics released' not in text or not re.search(
            r'audio end .*underruns 0 dropped 0 .*errors 0', text):
        raise ValueError(f'{mode}: exit/audio')
    if re.search(r'(?:omitted|texture skips|alloc failures|overflow) [1-9]', text):
        raise ValueError(f'{mode}: render capacity')
    rows = re.findall(r'CTR96 cart (\d+) skins (\d+) verts (\d+) idx (\d+) .* free (\d+) KiB', text)
    if [r[0] for r in rows] != ['60', '180', '360']:
        raise ValueError(f'{mode}: missing checkpoints')
    for frame, parts, vertices, indices, free in rows:
        image = np.fromfile(folder / f'cart96-{frame}.bgr', dtype=np.uint8).reshape(240, -1, 3)
        if image.shape[1] not in (400, 800):
            raise ValueError(f'{mode}: bad capture dimensions')
        yield frame, (parts, vertices, indices), int(free), image[20:].astype(np.int16)


def compare(root, modes, reference='OFF', sheets=False):
    baseline = list(cart(root, reference))
    for mode in modes:
        if sheets:
            from PIL import Image
            sheet = Image.new("RGB", (800, 660))
        for row, (ref, test) in enumerate(zip(baseline, cart(root, mode), strict=True)):
            if sheets:
                for col, image in enumerate((ref[3], test[3])):
                    shot = Image.fromarray(image[:, :, ::-1].astype(np.uint8))
                    sheet.paste(shot.resize((400, 220)), (col*400, row*220))
            delta = abs(ref[3] - test[3])
            print(f'{mode:6} frame {test[0]:3} free {test[2]-ref[2]:+5} KiB '
                  f'parts/verts/idx {"/".join(test[1])} same geometry counts {ref[1]==test[1]} '
                  f'mean {delta.mean():.4f} max {delta.max()} pixels >=16 {(delta.max(axis=2)>=16).sum()}')
        if sheets:
            sheet.save(root / f'cart-{reference}-{mode}.png')


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument('root', type=Path)
    parser.add_argument('modes', nargs='*')
    parser.add_argument('--reference', default='OFF')
    parser.add_argument('--sheets', action='store_true')
    args = parser.parse_args()
    compare(args.root, args.modes or ['V', 'Z', 'H', 'P', 'VZHP'], args.reference, args.sheets)
