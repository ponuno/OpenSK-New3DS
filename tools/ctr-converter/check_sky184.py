"""Verify the packed sky and the independently decoded fallback panorama."""
from pathlib import Path
import sys

import numpy as np


def decode(raw, width, height):
    y, x = np.indices((height, width))
    idx = (y//8*(width//8)+x//8)*64
    for bit in range(3):
        idx += ((x >> bit & 1) + 2*(y >> bit & 1)) << (2*bit)
    return np.frombuffer(raw, "<u2")[idx]


def check(sky, panorama):
    data = Path(sky).read_bytes()
    assert len(data) == 1048580 and data[:4] == b"SKY4"
    offset = 4
    for w, h in [(256, 256)]*7 + [(128, 128), (256, 64)]:
        end = offset + 2*w*h
        image = decode(data[offset:end], w, h)
        assert np.ptp(image & 15) > 0, (offset, "flat alpha")
        offset = end
    old = decode(Path(panorama).read_bytes(), 1024, 512)
    new = decode(data[offset:], 256, 128)
    for shift, mask in [(11, 31), (5, 63), (0, 31)]:
        values = (old >> shift) & mask
        expected = (values.reshape(128, 4, 256, 4).sum(axis=(1, 3))+8)//16
        np.testing.assert_array_equal(expected, (new >> shift) & mask)
    print("9 weather maps, 32768 fallback pixels, 1 MiB")


if __name__ == "__main__":
    check(*sys.argv[1:])
