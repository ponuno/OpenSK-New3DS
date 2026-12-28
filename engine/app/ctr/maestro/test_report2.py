"""Run with the path to one complete Lab 2 all-profile reference."""
from pathlib import Path
import sys
import tempfile
import unittest

import report2

REFERENCE = None


class Lab2(unittest.TestCase):
    def setUp(self):
        if REFERENCE is None:
            self.skipTest("Pass an all-profile reference to test_report2.py")
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.run_dir = Path(tmp.name)
        for name in ("events.csv", "frames.bin"):
            (self.run_dir/name).write_bytes((REFERENCE/name).read_bytes())

    def test_complete(self):
        header, results, images, samples = report2.read(self.run_dir)
        expected = (38, 85, 1160) if header[1] == "2" else (36, 81, 1080)
        self.assertEqual((len(results), images, samples), expected)
        self.assertFalse(any(issues for _, issues, _ in results.values()))

    def test_corruption(self):
        frames = self.run_dir/"frames.bin"
        with frames.open("r+b") as f:
            old = f.read(1)[0]
            f.seek(0)
            f.write(bytes([old ^ 1]))
        with self.assertRaises(ValueError):
            report2.read(self.run_dir)

    def test_journal(self):
        path = self.run_dir/"events.csv"
        original = path.read_text(encoding="ascii")
        for old, new in (("block,2,1,", "block,2,0,"), ("block,0,0,768", "block,0,0,0"),
                         ("time,0,", "time,1,"), ("end,complete", "end,cancelled")):
            with self.subTest(field=old):
                path.write_text(original.replace(old, new, 1), encoding="ascii")
                with self.assertRaises(ValueError):
                    report2.read(self.run_dir)

    def test_burst_missing_hit(self):
        case = ("burst", "burst16", "burst16", 16, 4096)
        data = report2.FRAME.pack(*([0x008000ff]*255+[0x007000ff]+[0]*3840))
        self.assertFalse(report2.valid_pixels(case, 0, data, 256, 0))


if __name__ == "__main__":
    REFERENCE = Path(sys.argv.pop(1))
    unittest.main()
