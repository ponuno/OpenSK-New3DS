"""Package the prepared unix125 tree and isolated desktop runtimes on Linux."""
import argparse
import hashlib
import plistlib
from pathlib import Path
import shutil
import subprocess
import tempfile
from PIL import Image

here = Path(__file__).resolve().parent
repo = here.parents[1]
build = repo / "build"
prepared = build / "unix125"


def check(path, digest):
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Unexpected download: {path}")


def populate(dest, work, platform):
    native = work / (platform + "-cross")
    for folder in ("lists", "scripts", "licenses"):
        shutil.copytree(prepared/folder, dest/folder, ignore=shutil.ignore_patterns("__pycache__"))
    shutil.copyfile(here/"unix/gui.py", dest/"scripts/gui.py")
    shutil.copyfile(repo/"LICENSE", dest/"LICENSE")
    tools = sorted((native/"tools/bin").glob("osk-*"))
    if len(tools) != 44:
        raise ValueError(f"Expected 44 tools, found {len(tools)}")
    (dest/"bin").mkdir()
    for binary in tools + [native/"audio/ffmpeg"]:
        with binary.open("rb") as f:
            header = f.read(20)
        if platform == "mac":
            valid = header[:8] == bytes.fromhex("cffaedfe0c000001")
        else:
            valid = header[:6] == b"\x7fELF\x02\x01" and header[18:20] == b">\0"
        if not valid:
            raise ValueError(binary)
        shutil.copy(binary, dest/"bin")

    py = work/platform/"python"
    (dest/"python/bin").mkdir(parents=True)
    shutil.copy(py/"bin/python3.12", dest/"python/bin")
    shutil.copytree(py/"lib", dest/"python/lib", ignore=shutil.ignore_patterns(
        "__pycache__", "pip", "pip-*.dist-info", "direct_url.json", "pkgconfig", "bin",
        "*.a", "*.tbd.in", "tests", "ensurepip"))
    licenses = dest/"licenses"
    for file in ("tk.txt", "tcl.txt", "zig/ziglang/lib/libcxx/LICENSE.TXT",
                 "zlib-1.3.1/LICENSE", "ffmpeg-7.1.2/COPYING.LGPLv2.1"):
        shutil.copyfile(work/file, licenses/(Path(file).parent.name+"-"+Path(file).name if "/" in file else file))
    shutil.copyfile(work/"ffmpeg.tar.xz", licenses/"ffmpeg-7.1.2.tar.xz")
    shutil.copyfile(here/"unix/audio-desktop.sh", licenses/"audio-desktop.sh")
    shutil.copyfile(here/"unix/cross-desktop.sh", licenses/"cross-desktop.sh")
    (licenses/"README.txt").write_text(
        "FFmpeg 7.1.2 (LGPL 2.1+) runs as a separate XWMA decoder. Source and build scripts included.\n"
        "Python 3.12: python/lib/python3.12/LICENSE.txt. Package licenses: site-packages/*.dist-info.\n"
        "Python runtime: https://github.com/astral-sh/python-build-standalone/releases/tag/20261215\n")
    if any(p.suffix.lower() in {".osk", ".oss", ".oswz", ".bsa", ".esm", ".log", ".key"}
           for p in dest.rglob("*")):
        raise ValueError("Unexpected local data")


def package(work, platform):
    check(work/"ffmpeg.tar.xz", "089bc60fb59d6aecc5d994ff530fd0dcb3ee39aa55867849a2bbc4e555f9c304")
    icon = Image.open(repo/"engine/app/ctr/home96/icon.png").convert("RGBA").resize((256,256), Image.Resampling.LANCZOS)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        stage = Path(tmp)
        if platform == "mac":
            app = stage/"OpenSK Converter.app"
            contents = app/"Contents"
            dest = contents/"Resources"
            populate(dest, work, platform)
            (contents/"MacOS").mkdir()
            subprocess.run([work/"mac-cross/cross-cc", "-Os", "-s", here/"unix/mac-main.c",
                            "-o", contents/"MacOS/OpenSK"], check=True)
            shutil.copyfile(here/"unix/desktop", dest/"desktop")
            (dest/"desktop").chmod(0o755)
            icon.save(dest/"OpenSK.icns")
            (contents/"Info.plist").write_bytes(plistlib.dumps(dict(
                CFBundleExecutable="OpenSK", CFBundleName="OpenSK Converter",
                CFBundleIdentifier="io.github.ponuno.opensk.converter", CFBundlePackageType="APPL",
                CFBundleIconFile="OpenSK.icns", CFBundleShortVersionString="1.3.0", CFBundleVersion="1072",
                NSHighResolutionCapable=True, LSMinimumSystemVersion="12.0")))
            result = stage/"OpenSK-3DS-macOS-arm64.zip"
            subprocess.run(["zip","-q","-r",result,app.name], cwd=stage, check=True)
        else:
            check(work/"runtime","617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46")
            dest = stage/"AppDir"
            populate(dest, work, platform)
            shutil.copyfile(work/"runtime.txt", dest/"licenses/AppImage-runtime.txt")
            shutil.copyfile(here/"unix/desktop", dest/"AppRun")
            (dest/"AppRun").chmod(0o755)
            icon.save(dest/"opensk.png")
            (dest/".DirIcon").symlink_to("opensk.png")
            (dest/"opensk.desktop").write_text(
                "[Desktop Entry]\nType=Application\nName=OpenSK Converter\nExec=AppRun\n"
                "Icon=opensk\nTerminal=false\nCategories=Utility;\n")
            result = stage/"OpenSK-3DS-Linux-x64.AppImage"
            subprocess.run(["mksquashfs", dest, result, "-offset", str((work/"runtime").stat().st_size),
                            "-noappend", "-all-root", "-no-progress", "-comp", "zstd"], check=True)
            with result.open("r+b") as f:
                f.write((work/"runtime").read_bytes())
            result.chmod(0o755)
        shutil.copy(result, build/result.name)
        print(result.name, result.stat().st_size, hashlib.sha256(result.read_bytes()).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("work", type=Path)
    parser.add_argument("platform", choices=("linux", "mac"))
    args = parser.parse_args()
    package(args.work.resolve(), args.platform)
