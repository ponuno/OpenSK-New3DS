"""Optional 3DS LAND benchmark pack. Requires numpy, etcpak and texture2ddecoder."""
from pathlib import Path
import argparse
import mmap
import struct
import numpy as np
import etcpak
import texture2ddecoder
from bake55 import toc_terrain_offsets


def decode(raw, rgb):
    y, x = np.indices((128, 128))
    spread = np.array([0, 1, 4, 5, 16, 17, 20, 21])
    offset = ((y // 8) * 16 + x // 8) * 64 + spread[x % 8] + 2 * spread[y % 8]
    v = np.frombuffer(raw, '<u2')[offset]
    if not rgb:
        # Terrain draws opaque, including for layer maps with an alpha channel.
        return np.stack((v >> 12, (v >> 8) & 15, (v >> 4) & 15), axis=-1)
    return np.stack((v >> 11, (v >> 5) & 63, v & 31), axis=-1)


def tile(blocks, n, reverse=False):
    # 8x8 tiles contain four 4x4 blocks. PICA reads each block little endian.
    a = np.frombuffer(blocks, np.uint8)
    shape = (n//8, n//8, 2, 2, 8) if reverse else (n//8, 2, n//8, 2, 8)
    return a.reshape(shape).swapaxes(1, 2)[..., ::-1].tobytes()


def convert(src, dst):
    data = src.read_bytes()
    if len(data) != 4 + 120 * 32776 or struct.unpack_from('<I', data)[0] != 120:
        raise ValueError('invalid land55.bin')
    slots = [None] * 120
    errors = []
    for i in range(120):
        off = 4 + i * 32776
        x, y, q = struct.unpack_from('<hhI', data, off)
        key = ((y + 14) * 5 + x - 3) * 4 + q
        if not (3 <= x <= 7 and -14 <= y <= -9 and q < 4) or slots[key] is not None:
            raise ValueError('bad or duplicate quadrant')
        slots[key] = (data[off+8:off+32776], True)
    # Outside the baked area (including Helgen), LAND uses the first resident
    # layer map. Store the original keys so the renderer can use the same layer.
    root = src.parent
    index = (root / 'maps58.idx').read_bytes()
    maps = {k: (o,w,h,r) for k,o,w,h,r in struct.iter_unpack('<QIHHI', index[4:])}
    keys = set()
    with (root / 'world_tamriel.osk').open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as world:
        for off in toc_terrain_offsets(world):
            for q in range(4):
                keys.update(k for k in struct.unpack_from('<5Q', world, off+56+56*q) if k in maps)
    keys = sorted(k for k in keys if maps[k][1:3] == (128, 128))
    if not 0 < len(keys) <= 64:
        raise ValueError('unsupported terrain layer count')
    with (root / 'maps58.bin').open('rb') as f:
        for key in keys:
            offset, _, _, rgb = maps[key]
            f.seek(offset)
            slots.append((f.read(32768), rgb))
    print('terrain layer maps:', len(keys))
    for key, (raw, rgb565) in enumerate(slots):
        v = decode(raw, rgb565)
        maximum = np.array([31, 63, 31] if rgb565 else [15, 15, 15])
        chain = bytearray()
        for n in (128, 64, 32, 16, 8):
            rgba = np.full((n, n, 4), 255, np.uint8)
            rgba[:, :, :3] = (v * 255 + maximum//2) // maximum
            blocks = etcpak.compress_etc1_rgb(rgba.tobytes(), n, n)
            packed = tile(blocks, n)
            decoded = texture2ddecoder.decode_etc1(tile(packed, n, True), n, n)
            rgb = np.frombuffer(decoded, np.uint8).reshape(n, n, 4)[:, :, 2::-1]
            errors.append(np.mean((rgb.astype(float) - rgba[:, :, :3])**2))
            chain.extend(packed)
            v = (v.reshape(n//2, 2, n//2, 2, 3).sum((1, 3)) + 2) // 4
        if len(chain) != 10912:
            raise ValueError('bad mip chain')
        slots[key] = chain
    mse = np.array(errors).reshape(-1, 5)
    print('PSNR by mip (dB)', np.round(10*np.log10(255**2/mse.mean(axis=0)), 2),
          'worst base', round(10*np.log10(255**2/mse[:, 0].max()), 2))
    dst.write_bytes(b'ETC1M109' + struct.pack('<64Q', *(keys + [0]*(64-len(keys)))) + b''.join(slots))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.source.resolve() == args.output.resolve():
        parser.error('use a separate output file')
    convert(args.source, args.output)
