"""Build an optional adaptive PICA map stream beside the unchanged maps58.idx.

python maps110.py DATA_DIRECTORY build/maps110.bin
Requires numpy, etcpak and texture2ddecoder. Never modifies source packs.
"""
import argparse
import mmap
from pathlib import Path
import struct
import tempfile
from collections import Counter

import etcpak
import numpy as np
import texture2ddecoder


def fnv(data):
    h = 2166136261
    for b in data:
        h = ((h ^ b) * 16777619) & 0xffffffff
    return h


def cpu_keys(root):
    """CPU skin shading samples diffuse and FaceGen tint; FX samples palettes."""
    keep = set()
    for path in root.glob('*.osk'):
        with path.open('rb') as f:
            header = f.read(64)
            if header[:4] != b'OSKP':
                continue
            n, _, toc = struct.unpack_from('<IIQ', header, 8)
            with mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as data:
                if toc + n*32 > len(data):
                    raise ValueError(f'bad table: {path}')
                for key, off, size, _, kind, flags, _ in struct.iter_unpack('<QQIIHHI', data[toc:toc+n*32]):
                    if kind != 1:
                        continue
                    if off+size > len(data) or size < 112 or data[off:off+4] != b'OSKM':
                        raise ValueError(f'unsupported mesh: {path} {key:x}')
                    count, = struct.unpack_from('<H', data, off+18)
                    start, = struct.unpack_from('<I', data, off+92)
                    if start+112*count > size:
                        raise ValueError(f'bad material table: {path} {key:x}')
                    for j in range(count):
                        diffuse, _, glow, _, palette, flags, shader = struct.unpack_from(
                            '<5QIB', data, off+start+112*j)
                        if shader in (4, 9):
                            keep.update((diffuse, glow))
                        if flags & (3 << 21):
                            keep.add(palette)
    if not keep - {0}:
        raise ValueError('missing actor/FX material data')
    return keep


def encode(v, rgb):
    """Input is raster-order RGB565 or RGBA4. Return PICA blocks and RGB MSE."""
    h, w = v.shape
    pixels = np.full((h, w, 4), 255, np.uint8)
    if rgb:
        pixels[:, :, :3] = (np.stack((v >> 11, (v >> 5) & 63, v & 31), -1)*255 +
                            [15, 31, 15]) // [31, 63, 31]
    else:
        pixels[:, :, :3] = np.stack((v >> 12, (v >> 8) & 15, (v >> 4) & 15), -1)*17
    blocks = etcpak.compress_etc1_rgb(pixels.tobytes(), w, h)
    decoded = texture2ddecoder.decode_etc1(blocks, w, h)
    color = np.frombuffer(decoded, np.uint8).reshape(h, w, 4)[:, :, 2::-1]
    error = ((color.astype(np.float32)-pixels[:, :, :3])**2).mean()
    out = np.frombuffer(blocks, np.uint8).reshape(h//4, w//4, 8)[:, :, ::-1]
    if not rgb:
        # Alpha precedes color. Low nibble is (0,0), next is (0,1).
        a = (v & 15).astype(np.uint8).reshape(h//4, 4, w//4, 4)
        a = a.transpose(0, 2, 3, 1).reshape(h//4, w//4, 16)
        out = np.concatenate((a[:, :, ::2] | (a[:, :, 1::2] << 4), out), axis=2)
    return out.reshape(h//8, 2, w//8, 2, -1).swapaxes(1, 2).tobytes(), error


def candidates187(path):
    with path.open('rb') as f:
        count, = struct.unpack('<I', f.read(4))
        for _ in range(count):
            key, w, h, rgb = struct.unpack('<QIII', f.read(20))
            if rgb != 1 or not (16 <= w <= 128 and 16 <= h <= 128):
                raise ValueError('invalid detail map')
            raw = f.read(2*w*h)
            if len(raw) != 2*w*h:
                raise ValueError('short detail map')
            yield key, (w, h, raw)
        if f.read(1):
            raise ValueError('extra detail data')


def chain187(v, rgb, levels):
    chain = bytearray()
    for i in range(levels):
        block, mse = encode(v, rgb)
        if mse > 65.025:  # 30 dB at every level
            return None
        chain.extend(block)
        if i+1 < levels:
            c = np.stack((v>>11,(v>>5)&63,v&31),-1)
            c = (c.reshape(v.shape[0]//2,2,v.shape[1]//2,2,3).sum((1,3))+2)//4
            v = ((c[:,:,0]<<11)|(c[:,:,1]<<5)|c[:,:,2]).astype('<u2')
    return chain


def convert(root, dst, detail=None):
    candidates = dict(candidates187(detail)) if detail else {}
    accepted = 0
    index = (root/'maps58.idx').read_bytes()
    count, = struct.unpack_from('<I', index)
    if not 0 < count <= 9215 or len(index) != 4+20*count:
        raise ValueError('invalid maps58.idx')
    if dst.exists():
        with dst.open('rb') as previous:
            if previous.read(8) != b'MAPS110A':
                raise ValueError('refusing to overwrite unrelated file')
    keep = cpu_keys(root)
    totals, sizes, masks = Counter(), Counter(), {}
    table = bytearray()
    raw_bytes = gpu_bytes = 0
    with (root/'maps58.bin').open('rb') as src, tempfile.NamedTemporaryFile(
            dir=dst.parent, delete=False) as out:
        tmp = Path(out.name)
        try:
            out.seek(16+4*count)
            for key, off, w, h, rgb in struct.iter_unpack('<QIHHI', index[4:]):
                if (w not in (8,16,32,64,128) or h not in (8,16,32,64,128)
                        or rgb > 1 or off < 20):
                    raise ValueError('invalid dimensions or format')
                src.seek(off-20)
                if src.read(20) != struct.pack('<QIII',key,w,h,rgb):
                    raise ValueError(f'index mismatch at {key:x}')
                raw = src.read(2*w*h)
                if len(raw) != 2*w*h:
                    raise ValueError('truncated texture')
                if (w,h) not in masks:
                    y,x = np.indices((h,w))
                    spread = np.array([0,1,4,5,16,17,20,21])
                    masks[w,h] = ((y//8)*(w//8)+x//8)*64 + spread[x%8]+2*spread[y%8]
                levels = min(w,h).bit_length()-3 if rgb else 1
                original = sum(len(raw) >> (2*i) for i in range(levels))
                raw_bytes += original
                kind = 'CPU' if key in keep else 'quality'
                payload = raw
                if key not in keep:
                    v = np.frombuffer(raw, '<u2')[masks[w,h]]
                    chain = chain187(v, rgb, levels)
                    if chain is not None:
                        kind = 'ETC1' if rgb else 'ETC1A4'
                        payload = chain
                    # Preserve the original storage choice, even if the new
                    # image crosses the ETC1 quality threshold in either direction.
                    if rgb and key in candidates:
                        cw, ch, pixels = candidates[key]
                        if (cw, ch) != (w, h):
                            raise ValueError('detail map profile mismatch')
                        if chain is not None:
                            pixels = chain187(np.frombuffer(pixels, '<u2')[masks[w,h]], rgb, levels)
                        if pixels is not None:
                            payload = pixels
                            accepted += 1
                packed = kind.startswith('ETC')
                table.extend(struct.pack('<I',out.tell() | (int(packed)<<31)))
                out.write(payload)
                totals[kind] += 1
                sizes[kind] += len(payload)
                gpu_bytes += len(payload) if packed else original
            out.seek(0)
            out.write(struct.pack('<8sII', b'MAPS110A', count, fnv(index+table)))
            out.write(table)
            out.close()
            tmp.replace(dst)
        finally:
            out.close()
            tmp.unlink(missing_ok=True)
    print(totals, sizes, 'GPU bytes', raw_bytes, '->', gpu_bytes, 'file', dst.stat().st_size)
    if detail:
        print('CTR187 detail maps', accepted, 'of', len(candidates))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    detail = args.root/'detail187.bin'
    convert(args.root, args.output, detail if detail.is_file() else None)
