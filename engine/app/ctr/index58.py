"""Index build/ctr58/maps58.bin into build/ctr58/maps58.idx so the runtime can locate any
texture's tiled texels without scanning the whole file.

Input: build/ctr58/maps58.bin per engine/app/ctr/maps.sh -- u32 count, then per texture
u64 osk_path_key, u32 width, u32 height, u32 isRGB565 (1 or 0), then width*height u16
PICA200 8x8-tiled texels. Validated while indexing:
- keys are nonzero osk_path_key values (top bit clear per shared/include/osk/hash.h) and
  unique (maps.cpp dedupes, so a duplicate means corruption);
- width and height are powers of two in 8..128 (convert()'s extent() at the 128 cap,
  tools/oskc/main_ctr.cpp);
- isRGB565 is 0 or 1;
- the records cover the file exactly: no truncated header or pixel payload, no trailing
  bytes.

Output (little-endian, no padding): u32 count, then per texture one 20-byte <QIHHI record
in file order -- u64 key, u32 byte offset of the texture's pixels in maps58.bin, u16 width,
u16 height, u32 isRGB565.

Usage: python engine/app/ctr/index58.py
"""
import struct, sys
from pathlib import Path

if len(sys.argv) >= 3:
    maps_path = Path(sys.argv[1])
    out_path = Path(sys.argv[2])
else:
    root = Path(__file__).resolve().parents[3]
    maps_path = root / 'build' / 'ctr58' / 'maps58.bin'
    out_path = root / 'build' / 'ctr58' / 'maps58.idx'

HEADER = struct.Struct('<QIII')   # maps58.bin record header: key, width, height, isRGB565
RECORD = struct.Struct('<QIHHI')  # maps58.idx record: key, pixel offset, width, height, isRGB565
MAX_DIM = 128                     # convert()'s default limit (tools/oskc/main_ctr.cpp)


def parse_maps(data, path):
    """Validate maps58.bin bytes; return [(key, pixel_offset, w, h, is565), ...] in file order."""
    assert len(data) >= 4, f'{path}: too short for the u32 count ({len(data)} bytes)'
    count = struct.unpack_from('<I', data, 0)[0]
    records = []
    seen = set()
    off = 4
    for i in range(count):
        assert off + HEADER.size <= len(data), \
            f'{path}: record {i}: header at offset {off} truncated ({len(data)} bytes total)'
        key, w, h, is565 = HEADER.unpack_from(data, off)
        off += HEADER.size
        assert key != 0, f'{path}: record {i}: zero key'
        assert key >> 63 == 0, \
            f'{path}: record {i}: key {key:#018x} has the top bit set, not an osk_path_key'
        assert key not in seen, f'{path}: record {i}: duplicate key {key:#018x}'
        seen.add(key)
        for dim, name in ((w, 'width'), (h, 'height')):
            assert 8 <= dim <= MAX_DIM and (dim & (dim - 1)) == 0, \
                f'{path}: record {i}: {name} {dim} not a power of two in 8..{MAX_DIM}'
        assert is565 in (0, 1), f'{path}: record {i}: isRGB565 {is565} not 0 or 1'
        assert off <= 0xffffffff, f'{path}: record {i}: pixel offset {off} exceeds u32'
        pixels = w * h * 2
        assert off + pixels <= len(data), \
            f'{path}: record {i} ({w}x{h}): {pixels} pixel bytes at offset {off},' \
            f' only {len(data) - off} left'
        records.append((key, off, w, h, is565))
        off += pixels
    assert off == len(data), f'{path}: {len(data) - off} trailing bytes after {count} records'
    return records


def build_index(maps_path, out_path):
    data = maps_path.read_bytes()
    records = parse_maps(data, maps_path)
    with open(out_path, 'wb') as f:
        f.write(struct.pack('<I', len(records)))
        for record in records:
            f.write(RECORD.pack(*record))
    size = out_path.stat().st_size
    assert size == 4 + len(records) * RECORD.size, f'{out_path}: unexpected size {size}'
    rgb565 = sum(1 for r in records if r[4])
    print(f'{maps_path.name}: {len(records)} textures validated'
          f' ({rgb565} rgb565, {len(records) - rgb565} rgba4)')
    print(f'wrote {out_path}: u32 count {len(records)},'
          f' {len(records)} <QIHHI records, {size} bytes')


def main():
    build_index(maps_path, out_path)


if __name__ == '__main__':
    main()
