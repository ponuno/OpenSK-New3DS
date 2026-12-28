"""Pass the completed all-profile directory produced by azahar.py --lab4 all."""
import sys
import tempfile
import unittest
from pathlib import Path

import report4
import shaders4


class Tests(unittest.TestCase):
    def test_shader(self):
        for reject in (False, True):
            text = shaders4.generate(reject)
            self.assertEqual(text.count("    emit\n"), 32)
            self.assertEqual(text.count(", prim\n"), 16)
            self.assertEqual(text.count("jmpc"), 2+int(reject))

    def test_plan(self):
        self.assertEqual(report4.plan("all"), report4.plan("cull")+report4.plan("lod"))
        for level in (2, 8, 16):
            for pct in (0,10,25,50,75,100):
                mask = report4.oracle(1000,level,pct)
                self.assertEqual(mask[::4].count(255), level*pct*10)
        self.assertEqual([report4.oracle(*case)[::4].count(255)
                          for case in report4.plan("probe")], [64,270,132,0])

    def test_log(self):
        if not reference:
            self.skipTest("Pass an all-profile run")
        self.assertEqual(report4.read(reference)[2:], (72,1440))
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)
            log, raw = path/"events.csv", path/"frames.bin"
            source = (reference/log.name).read_text()
            data = (reference/raw.name).read_bytes()
            raw.write_bytes(data)
            log.write_text(source.split("begin,0,1\nimage,3,")[0])
            with self.assertRaises(ValueError):
                report4.read(path)
            self.assertEqual(report4.read(path,True)[2:], (3,60))
            for a,b in (("begin,3,0","begin,3,1"), ("time,0,","time,9,"), ("test,0,","test,1,")):
                log.write_text(source.replace(a,b,1))
                with self.assertRaises(ValueError):
                    report4.read(path)
            log.write_text(source)
            raw.write_bytes(bytes([data[0]^1])+data[1:])
            with self.assertRaises(ValueError):
                report4.read(path)


reference = None
if __name__ == "__main__":
    if len(sys.argv)>1:
        reference = Path(sys.argv.pop(1))
    unittest.main()
