"""Host-only checks. No SDK, captures, emulator or third-party packages."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest

import report


def fixture(path, shift=0):
    """Construct two complementary half-planes and simulate b15."""
    events = ["lab,1,unit,matrix,fixed,1,255,0,0"]
    seq = 0
    with (path / "frames.bin").open("wb") as stream:
        for bits in (8, 16):
            for case in report.CASES:
                for variant in report.VARIANTS:
                    first = 0x00ff00ff if case == "preset" else 0xff0000ff
                    second = 0xff0000ff if case == "reset" else 0x00ff00ff
                    if case in ("front", "inv_back"):
                        first = 0
                    if variant == "negative" or case in ("back", "inv_front"):
                        second = 0
                    data = report.FRAME.pack(*([first]*2048 + [second]*2048))
                    if shift:
                        data = data[4:] + data[:4]
                    if variant == "full":
                        ref = data
                    events.append(f"begin,{seq},fixed,{bits},{case},{variant},0")
                    events.append(f"image,{seq}," + ",".join(map(str, report.stats(data, ref))))
                    stream.write(data)
                    seq += 1
    events.append(f"end,complete,{seq},0,0")
    (path / "events.csv").write_text("\n".join(events)+"\n", encoding="ascii")


class Reports(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.base = Path(cls.temp.name)
        fixture(cls.base)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.path = Path(temp.name)
        self.events = self.path / "events.csv"
        self.frames = self.path / "frames.bin"
        self.events.write_bytes((self.base / self.events.name).read_bytes())
        self.frames.write_bytes((self.base / self.frames.name).read_bytes())

    def test_complete(self):
        self.assertEqual(report.read_run(self.path)[-1], [])

    def test_aborted(self):
        self.events.write_text(self.events.read_text().split("end,")[0])
        with self.assertRaisesRegex(ValueError, "incomplete"):
            report.read_run(self.path)

    def test_corrupt_blue_channel(self):
        # Does not affect coverage, red or green counters.
        with self.frames.open("r+b") as f:
            f.seek(1)
            f.write(b"\x01")
        with self.assertRaisesRegex(ValueError, "Expected"):
            report.read_run(self.path)

    def test_truncated(self):
        self.frames.write_bytes(b"")
        with self.assertRaisesRegex(ValueError, "Short frame"):
            report.read_run(self.path)

    def test_wrong_order(self):
        self.events.write_text(self.events.read_text().replace("begin,0,", "begin,2,"))
        with self.assertRaisesRegex(ValueError, "Expected"):
            report.read_run(self.path)

    def test_baseline_delta(self):
        fixture(self.path, shift=1)
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(report.render(self.path, self.base), 2)
        self.assertIn("pixels differ from baseline", (self.path / "report.html").read_text(encoding="utf-8"))

    def test_incompatible_baseline(self):
        self.events.write_text(self.events.read_text().replace(",unit,", ",other,"))
        with self.assertRaisesRegex(ValueError, "Baseline build"):
            report.render(self.path, self.base)


if __name__ == "__main__":
    unittest.main()
