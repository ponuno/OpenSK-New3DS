"""Lossless region repacker for WSL (liblz4). Source files remain untouched."""
import ctypes as c
from pathlib import Path
import struct
import sys

lz = c.CDLL("liblz4.so.1")
compress = lz.LZ4_compress_HC
decode = lz.LZ4_decompress_safe
for f in (compress, decode):
    f.argtypes = [c.c_char_p, c.c_char_p, c.c_int, c.c_int]
compress.argtypes = compress.argtypes + [c.c_int]
scratch = c.create_string_buffer(512*512*2)
check = c.create_string_buffer(512*512*2)

def pack(src, dest):
    data = src.read_bytes()
    magic, count, size = struct.unpack_from('<III', data)
    assert magic == 0x30575243 and size == len(data)
    blob, instances = struct.unpack_from('<II',data,2124)
    pos = 9320 + 768*1024*2 + blob + instances*56
    out = bytearray(data[:pos])
    for _ in range(count):
        w, h = struct.unpack_from('<II', data, pos)
        pos += 8
        # Test 24 encodes the colour format in the high half of the width.
        assert w >> 16 in (0,1)
        n = (w & 0xffff)*h*2
        assert 0 < n <= len(scratch) and pos+n <= len(data)
        raw = data[pos:pos+n]
        pos += n
        length = compress(raw, scratch, n, n-1, 10)
        if length:
            assert decode(scratch, check, length, n) == n and check[:n] == raw
        out.extend(struct.pack('<III',w,h,length))
        out.extend(scratch[:length] if length else raw)
    out.extend(bytes(-len(out) % 16))
    start = (pos+15) & ~15
    assert start == struct.unpack_from('<I',data,12)[0]
    delta = len(out) - start
    for page in range(48):
        for layer in range(3):
            at = 12 + 44*page + 12*layer
            offset, length = struct.unpack_from('<II',data,at)
            if length:
                assert start <= offset <= size-length
                struct.pack_into('<I',out,at,offset+delta)
    struct.pack_into('<III',out,0,0x31575243,count,size+delta)
    tmp = dest.with_suffix('.tmp')
    with tmp.open('wb') as f:
        f.write(out)
        f.write(memoryview(data)[start:])
    assert tmp.stat().st_size == size+delta
    tmp.replace(dest)
    return size, size+delta, count

if __name__ == '__main__':
    source, target = map(Path, sys.argv[1:3])
    assert source.resolve() != target.resolve()
    (target/'regions').mkdir(parents=True, exist_ok=True)
    (target/'rooms').mkdir(exist_ok=True)
    selected = set(sys.argv[3:])
    totals = [0,0,0]
    files = sorted((source/'regions').glob('*.bin'))
    assert files and selected.issubset({p.stem for p in files})
    for p in (list(source.glob('*.bin')) + list((source/'rooms').glob('*.bin')) + files):
        dest = target / p.relative_to(source)
        if not dest.exists():
            dest.hardlink_to(p)
    for p in files:
        if selected and p.stem not in selected:
            continue
        stats = pack(p, target/'regions'/p.name)
        totals = [a+b for a,b in zip(totals,stats)]
        if selected:
            print(p.name,stats)
    print('regions, original bytes, packed bytes, textures:',len(selected) or len(files),*totals)
