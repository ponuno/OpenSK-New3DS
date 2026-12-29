"""Exercise the unpacked Windows distribution, without a checkout on PATH."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile


def verify(archive, data, expected_maps=()):
    with tempfile.TemporaryDirectory(prefix="OpenSK portable ") as tmp:
        with zipfile.ZipFile(archive) as z:
            z.extractall(tmp)
        root = Path(tmp)/"OpenSK-3DS"
        python = root/"python/python.exe"
        assert (root/"OpenSK.exe").read_bytes()[:2] == b"MZ"
        env = dict(os.environ, PATH=os.environ["SystemRoot"]+"\\System32",
                   PYTHONHOME="X:\\missing", PYTHONPATH="X:\\missing")
        out = Path(tmp)/"Export 93"
        cmd = [python,"-I","-u",root/"scripts/portable93.py","--data",data,"--output",out]
        result = subprocess.run(cmd,env=env,cwd=tmp)
        if result.returncode:
            if (out/"conversion.log").exists():
                with (out/"conversion.log").open("rb") as f:
                    f.seek(max(0,f.seek(0,2)-2048))
                    print(f.read().decode("utf8","replace"))
            raise SystemExit(result.returncode)
        entries = (out/"OpenSK.sha256").read_text().splitlines()
        files = {line.split("  ",1)[1] for line in entries}
        required = set(("world_tamriel.osk world_tamriel_batched.osk worlds.osk interiors.osk "
                        "meshes.osk collision.osk navmesh.osk navroute.osk physics.osk doors.osk "
                        "textures.osk maps58.bin maps58.idx maps110.bin oct94.bin land55.bin height26.bin ridge74.bin "
                        "clouds26.bin sky184.bin water25.bin rooms95.bin fx95.bin actors_npc.osk "
                        "sounds.osk music.osk soundscape.osk panels88.bin radar88.bin hud95.bin "
                        "language93.txt title93.bin chargen.osk chargen_tex.osk skillsky.osk "
                        "map.osk menu_meshes.osk menu_textures.osk menu_lock.osk menu_lock_tex.osk "
                        "menu_books.osk menu_books_tex.osk menu_notes.osk menu_notes_tex.osk "
                        "menu_particles.osk magic88.bin").split())
        assert required <= files, required-files
        for line in entries:
            expected,name = line.split("  ")
            assert 0 < (out/"OpenSK"/name).stat().st_size <= 0xffffffff,name
            with (out/"OpenSK"/name).open("rb") as f:
                assert hashlib.file_digest(f,"sha256").hexdigest()==expected,name
        if expected_maps:
            for name, expected in zip(("maps58.bin","maps58.idx"), expected_maps):
                with (out/"OpenSK"/name).open("rb") as f:
                    actual = hashlib.file_digest(f,"sha256").hexdigest()
                assert actual==expected.lower(), f"{name}: {actual} != {expected}"
                print(f"{name} sha256 {actual}")
        print(f"PASS: {len(entries)} verified files, isolated Windows runtime")


if __name__=="__main__":
    verify(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3:])
