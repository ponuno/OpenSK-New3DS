"""Bundle a tested 3DSX and verified Azahar captures. No emulator files."""
import argparse
import hashlib
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

from report import read_run, require

SRC = Path(__file__).resolve().parent
OUT = SRC.parents[3] / "build/ctr-maestro"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("controls", type=Path)
    parser.add_argument("all", type=Path)
    args = parser.parse_args()
    app = OUT / "sd/3ds/OpenSK-Lab/OpenSK-Lab.3dsx"
    digest = hashlib.sha256(app.read_bytes()).hexdigest()
    files = {f"sd/3ds/OpenSK-Lab/{app.name}": app}
    for name in ("LAB.ru.md", "report.py", "test_report.py"):
        files[name] = SRC / name
    for profile, repeats in (("controls", "1"), ("all", "3")):
        run = getattr(args, profile)
        header, _, _, _, issues = read_run(run)
        require(not issues and header[3:6] == [profile, "all", repeats], f"Wrong reference {run}")
        origin = (run / "origin.txt").read_text(encoding="ascii").splitlines()
        require(len(origin) == 2 and origin[0].startswith("Azahar exe SHA256 ")
                and origin[1] == f"3DSX SHA256 {digest}", "Wrong reference binary")
        for name in ("events.csv", "frames.bin", "origin.txt"):
            files[f"reference/{profile}/{name}"] = run / name
    output = OUT / "OpenSK-Lab.zip"
    with ZipFile(output.with_suffix(".tmp"), "w", ZIP_DEFLATED) as z:
        hashes = []
        for name, file in files.items():
            data = file.read_bytes()
            z.writestr(name, data)
            hashes.append(f"{hashlib.sha256(data).hexdigest()}  {name}\n")
        z.writestr("SHA256SUMS", "".join(hashes))
    output.with_suffix(".tmp").replace(output)
    print(output, output.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
