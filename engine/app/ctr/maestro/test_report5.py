"""Use the single complete run produced by azahar.py --lab5."""
import sys
import tempfile
import unittest
from pathlib import Path

import report5
import shaders5


class Tests(unittest.TestCase):
    def test_differences(self):
        ref = [0x102030ff]*4+[0]
        data = [0x11212fff,0x102032ff,0x102030fe,0x102030ff,0x100]
        self.assertEqual(report5.differences(data,ref,data),(4,3,0))
        self.assertEqual(report5.differences(data,ref,ref),(4,3,4))

    def test_shader(self):
        for cull in (False, True):
            source = shaders5.generate(cull)
            self.assertEqual(source.count("    emit\n"),12)
            self.assertEqual(source.count(", prim\n"),6)
            self.assertEqual(source.count("jmpc"),8 if cull else 2)

    def test_run(self):
        if not reference:
            self.skipTest("Pass a run directory")
        results,images,samples = report5.read(reference)
        self.assertEqual((len(results),images,samples),(15,96,960))
        for (mode,n,spread),frames,times,issues,bounds in results:
            self.assertFalse(issues)
            self.assertEqual(len(times[3]),0 if n==32 else 20)
            for rejected,*levels in bounds:
                self.assertEqual(rejected>0,bool(spread))
                if n>32:
                    self.assertTrue(all(levels))
            if mode=="walk":
                self.assertGreater(len(set(bounds)),1)
            if mode!="static":
                self.assertNotEqual(frames[0],frames[4])

    def test_interruption_and_corruption(self):
        if not reference:
            self.skipTest("Pass a run directory")
        with tempfile.TemporaryDirectory() as d:
            run = Path(d)
            log,raw = run/"events.csv",run/"frames.bin"
            source = (reference/log.name).read_text()
            data = (reference/raw.name).read_bytes()
            raw.write_bytes(data)
            log.write_text(source.split("image,21,")[0])
            with self.assertRaises(ValueError):
                report5.read(run)
            self.assertEqual(report5.read(run,True)[1:],(20,80))
            for a,b in (("bounds,0,0,0,0,32","bounds,0,1,0,0,32"),
                        ("begin,4,0","begin,4,1"), ("time,0,","time,9,")):
                log.write_text(source.replace(a,b,1))
                with self.assertRaises(ValueError):
                    report5.read(run)
            log.write_text(source)
            raw.write_bytes(bytes([data[0]^1])+data[1:])
            with self.assertRaises(ValueError):
                report5.read(run)


reference = None
if __name__=="__main__":
    if len(sys.argv)>1:
        reference = Path(sys.argv.pop(1))
    unittest.main()
