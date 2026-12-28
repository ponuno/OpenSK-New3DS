"""Verify optional city visibility, stage selection and managed output cleanup."""
import argparse
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch
import cache95
import options95
import verify95
sys.path.insert(0, str(Path(__file__).resolve().parents[2]/"scripts"))
import world95


def pak(payload):
    head = struct.pack("<4sHHI4xQ", b"OSKP", 1, 64, 1, 64+len(payload))
    return head.ljust(64, b"\0")+payload+struct.pack("<QQI4xH6x", 1, 64, len(payload), 0)


def check_proxies(work):
    xlib = bytearray(88)
    struct.pack_into("<4s4I", xlib, 8, b"XLIB", 2, 8, 64, 72)
    struct.pack_into("<II", xlib, 64, 17, 18)
    struct.pack_into("<I", xlib, 72, 112)
    (work/"records.osk").write_bytes(pak(xlib))
    cell = bytearray(160+3*104)
    cell[:4] = b"OSKC"
    struct.pack_into("<II", cell, 48, 3, 160)
    for i in range(3):
        struct.pack_into("<IIHH", cell, 160+i*104, 17+i, 0, 65+i, 16)
    worlds = work/"worlds.osk"
    worlds.write_bytes(pak(cell))
    def fail(_):
        cell[171] = 1
        assert worlds.read_bytes() == pak(cell)
        raise RuntimeError("interrupted")
    c = SimpleNamespace(w=str(work/".work"), o=lambda n: str(work/n), echo=lambda _:None)
    converter = object.__new__(world95.World)
    converter.__dict__.update(vars(c))
    with patch.object(world95.vita.Converter, "stage_pvs", fail):
        try:
            converter.stage_pvs()
        except RuntimeError as err:
            assert str(err) == "interrupted"
        else:
            raise AssertionError("stage did not propagate failure")
    cell[171] = 0
    assert worlds.read_bytes() == pak(cell)


def check():
    parser = argparse.ArgumentParser()
    options95.arguments(parser)
    assert cache95.DEPENDENCIES["pvs"] == ("world", "light95")
    with TemporaryDirectory() as temp:
        out = Path(temp).resolve()
        work = out / "work"
        work.mkdir()
        check_proxies(work)
        c = SimpleNamespace(bin=temp, lang="English", echo=lambda _: None,
                            stage_textures95=None, stage_pvs=object())
        for argv in (["--pvs"], ["--redo", "pvs"], []):
            args = parser.parse_args(argv)
            with patch.object(cache95, "run") as run, patch("shutil.which", return_value="ffmpeg"):
                names = options95.convert(c, [("world", None), ("light95", None)], args,
                                          SimpleNamespace(STAGE_FORMAT={}))
            stages = run.call_args.args[1]
            assert ("pvs", c.stage_pvs) in stages if argv else "pvs" not in dict(stages)
            assert names == (["pvs.osk"] if argv else [])
            for name in ["worlds.osk", *names]:
                (work / name).write_bytes(name.encode())
            options95.publish(out, work, ["worlds.osk", *names])
            assert (out / "OpenSK/pvs.osk").exists() == bool(argv)
            assert ("pvs.osk" in verify95.entries(out)) == bool(argv)
    print("PASS: PVS optional, redo, SHA-256, removal")


if __name__ == "__main__":
    check()
