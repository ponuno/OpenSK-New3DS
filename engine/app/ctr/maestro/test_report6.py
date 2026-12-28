"""Pass the complete emulator run as the first argument."""
import sys
import tempfile
import unittest
from pathlib import Path

import report6
import shaders6


class Tests(unittest.TestCase):
    def test_shader(self):
        source = shaders6.generate()
        short,tail = source.split("jmpu b0, finish")
        for part,n in ((short,12),(tail,4)):
            self.assertEqual(part.count("    emit\n"),n)
            self.assertEqual(part.count(", prim\n"),n//2)
            self.assertEqual(part.count("mov uv,"),n)

    def test_differences(self):
        ref = [0,0x112233ff,0x334455ff]
        data = [0,0x112333ff,0]
        self.assertEqual(report6.compare(data,ref,data)[:5],(1,2,1,0,255))
        self.assertEqual(report6.compare(data,ref,ref)[3],2)

    def test_run(self):
        if not reference:
            self.skipTest("Pass an emulator run")
        _,results,images,samples = report6.read(reference)
        self.assertEqual((len(results),images,samples),(15,84,960))
        self.assertEqual(len({r[0][0] for r in results[:3]}),3)
        for i,(frames,times,issues,metrics,vb,gb) in enumerate(results):
            self.assertFalse(issues)
            self.assertTrue(all(m[0]>0 and m[1]==0 for m in metrics))
            if i>=3:
                self.assertEqual(frames,results[i-i%3][0])
                self.assertTrue(all(len(s)==20 for s in times))
                for v in (0,1):
                    self.assertGreater(report6.stats(times[v+2])[0],report6.stats(times[v])[0])
                if report6.PLAN[i][0]==384:
                    self.assertEqual((vb,gb),(179200,6912))

    def test_interruption_and_corruption(self):
        if not reference:
            self.skipTest("Pass an emulator run")
        with tempfile.TemporaryDirectory() as d:
            run = Path(d)
            log,raw = run/"events.csv",run/"frames.bin"
            source = (reference/log.name).read_text()
            data = (reference/raw.name).read_bytes()
            raw.write_bytes(data)
            log.write_text(source.split("image,17,")[0])
            with self.assertRaises(ValueError):
                report6.read(run)
            self.assertEqual(report6.read(run,True)[2:],(16,80))
            for a,b in (("asset,1,12","asset,1,16"),("begin,4,0","begin,4,1"),("time,0,","time,9,")):
                log.write_text(source.replace(a,b,1))
                with self.assertRaises(ValueError):
                    report6.read(run)
            log.write_text(source)
            raw.write_bytes(bytes([data[0]^1])+data[1:])
            with self.assertRaises(ValueError):
                report6.read(run)


reference = None
if __name__=="__main__":
    if len(sys.argv)>1:
        reference = Path(sys.argv.pop(1))
    unittest.main()
