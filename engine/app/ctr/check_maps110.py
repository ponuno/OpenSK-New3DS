"""Verify the stored PICA blocks against the original tiled textures, including all alpha nibbles."""
from pathlib import Path
import struct
import sys

import numpy as np
import texture2ddecoder
from maps110 import cpu_keys, fnv


def verify(root, path):
    keep = cpu_keys(root)
    index = (root/'maps58.idx').read_bytes()
    data = path.read_bytes()
    magic, n, checksum = struct.unpack_from('<8sII', data)
    cursor = 16+4*n
    if (magic != b'MAPS110A' or len(index) != 4+20*n or
            checksum != fnv(index+data[16:cursor])):
        raise ValueError('bad header or index hash')
    counts = [0,0,0]
    with (root/'maps58.bin').open('rb') as src:
        for i,(key,off,w,h,rgb) in enumerate(struct.iter_unpack('<QIHHI',index[4:])):
            entry, = struct.unpack_from('<I',data,16+i*4)
            if entry & 0x7fffffff != cursor:
                raise ValueError(f'wrong offset at {i}')
            src.seek(off)
            raw = src.read(2*w*h)
            if entry < 1<<31:
                if data[cursor:cursor+len(raw)] != raw:
                    raise ValueError(f'raw mismatch at {i}')
                cursor += len(raw)
                counts[0] += 1
                continue
            if key in keep:
                raise ValueError(f'packed CPU texture {key:x}')
            counts[1 if rgb else 2] += 1
            # Unswizzle with the inverse Morton permutation within each tile.
            v = np.frombuffer(raw,'<u2').reshape(h//8,w//8,2,2,2,2,2,2)
            v = v.transpose(0,2,4,6,1,3,5,7).reshape(h,w)
            while min(w,h) >= 8:
                size = w*h//2 if rgb else w*h
                blocks = np.frombuffer(data,np.uint8,size,cursor).reshape(h//8,w//8,2,2,-1)
                blocks = blocks.transpose(0,2,1,3,4).reshape(h//4,w//4,-1)
                cursor += size
                if not rgb:
                    a = blocks[:,:,:8]
                    a = np.stack((a&15,a>>4),-1).reshape(h//4,w//4,4,4)
                    if not np.array_equal(a.transpose(0,3,1,2).reshape(h,w),v&15):
                        raise ValueError(f'alpha mismatch at {i}')
                encoded = blocks[:,:,-8:][:,:,::-1].tobytes()
                decoded = texture2ddecoder.decode_etc1(encoded,w,h)
                actual = np.frombuffer(decoded,np.uint8).reshape(h,w,4)[:,:,2::-1]
                if rgb:
                    c = np.stack((v>>11,(v>>5)&63,v&31),-1)
                    expected = np.rint(c*255/[31,63,31])
                else:
                    expected = np.stack((v>>12,(v>>8)&15,(v>>4)&15),-1)*17
                if np.mean((actual.astype(float)-expected)**2) > 65.0251:
                    raise ValueError(f'quality at {i}, {w}x{h}')
                if not rgb or min(w,h)==8:
                    break
                c = (c[::2,::2]+c[1::2,::2]+c[::2,1::2]+c[1::2,1::2]+2)//4
                v = (c[:,:,0]<<11)|(c[:,:,1]<<5)|c[:,:,2]
                w,h = w//2,h//2
    if cursor != len(data):
        raise ValueError('trailing bytes')
    print('PASS raw/ETC1/ETC1A4',counts,'all mips >=30 dB, alpha exact')


if __name__ == '__main__':
    verify(Path(sys.argv[1]),Path(sys.argv[2]))
