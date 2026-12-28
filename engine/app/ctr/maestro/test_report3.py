"""Pass a complete Lab 3 all-profile run to exercise the verification path."""
import sys
import tempfile
import unittest
from pathlib import Path

import report3
import shapes3

REFERENCE = None


class Tests(unittest.TestCase):
    def test_schedules(self):
        import os
        with tempfile.TemporaryDirectory() as d:
            old = Path.cwd()
            try:
                os.chdir(d)
                for name, faces in shapes3.shapes.items():
                    shape = shapes3.generate(name, faces)
                    self.assertEqual(shape, shapes3.generate(name+"solid", faces, False))
                    self.assertNotIn("uv",Path(name+"solid.g.pica").read_text())
                    idx = list(map(int, shape.split("{")[-1].strip("}").split(",")))
                    self.assertEqual(len(idx),24)
                    for j, face in enumerate(faces):
                        self.assertEqual(set(idx[3*j:3*j+3]),set(face))
                    text = Path(name+".g.pica").read_text()
                    self.assertEqual(text.count("    emit\n"),24)
                    self.assertEqual(text.count(", prim\n"),8)
            finally:
                os.chdir(old)

    def test_complete(self):
        if REFERENCE is None:
            self.skipTest("Pass an all-profile run")
        _, results, images, samples = report3.read(REFERENCE)
        self.assertEqual((len(results),images,samples),(20,60,1200))
        self.assertFalse(any(row[1] for row in results.values()))

    def test_bad_records(self):
        if REFERENCE is None:
            self.skipTest("Pass an all-profile run")
        with tempfile.TemporaryDirectory() as d:
            run = Path(d)
            raw = (REFERENCE/"frames.bin").read_bytes()
            log = (REFERENCE/"events.csv").read_text()
            (run/"frames.bin").write_bytes(raw)
            for old,new in (("block,3,2","block,3,1"), ("time,0,","time,2,"), ("test,0,","test,5,")):
                (run/"events.csv").write_text(log.replace(old,new,1))
                with self.assertRaises(ValueError):
                    report3.read(run)
            (run/"events.csv").write_text(log)
            (run/"frames.bin").write_bytes(bytes([raw[0]^1])+raw[1:])
            with self.assertRaises(ValueError):
                report3.read(run)
            (run/"frames.bin").write_bytes(raw)
            (run/"events.csv").write_text(log.split("begin,4,1")[0])
            with self.assertRaises(ValueError):
                report3.read(run)
            self.assertEqual(report3.read(run,partial=True)[2:],(3,60))


if __name__ == "__main__":
    REFERENCE = Path(sys.argv.pop(1))
    unittest.main()
