"""Assemble the portable Windows release, never copying converted game files."""
import hashlib
import shutil
import subprocess
import tempfile
import sys
import zipfile
from pathlib import Path

root = Path(__file__).resolve().parents[2]
dest = root/"build/portable93"
scripts, lists = dest/"scripts",dest/"lists"
for folder in (scripts/"bakes",lists,dest/"licenses"):
    folder.mkdir(parents=True,exist_ok=True)
ctr = root/"engine/app/ctr"
# bake55's legacy CLI resolves parents[3] even when imported. Keep the module
# deep enough for installations directly under the drive root.
shutil.copyfile(ctr/"bake55.py",scripts/"bakes/bake55.py")
for src in (*(Path(__file__).with_name(n) for n in ("options95.py","cache95.py","verify95.py")),
            root/"scripts/convert_all.py",root/"scripts/pak_missing.py",Path(__file__).with_name("portable93.py"),
            Path(__file__).with_name("world95.py"),Path(__file__).with_name("skin95.py"),
            Path(__file__).with_name("fx95.py"),Path(__file__).with_name("spatial165.py"),
            Path(__file__).with_name("buried167.py"),
            Path(__file__).with_name("probes168.py"),
            root/"tools/oskc/skyline.py",root/"tools/oskc/ridges.py",
            *(ctr/n for n in ("pack93.py","title93.py","title_dragon93.py","index58.py","maps110.py","hud95.py",
                              "magic88.py","panels88.py","radar88.py"))):
    shutil.copyfile(src,scripts/src.name)
for src in [*(root/"tools/oskc/lists").glob("*.txt"),
            root/"build/loading93/list_maps58.txt",root/"build/ctr93/work/magicfx/placed_new.raw"]:
    if src.suffix == ".raw":
        name = "placed93.txt"
    elif src.name == "list_maps58.txt":
        name = "list93.txt"
    else:
        name = src.name
    (lists/name).write_bytes(src.read_bytes().replace(b"\r\n",b"\n"))
fx = (ctr/"effects92.sh").read_text().split("fx=(",1)[1].split(")",1)[0].split()
assert all(n.endswith(".nif") for n in fx)
(lists/"fx93.txt").write_text("\n".join(fx)+"\n",newline="\n")
shutil.copyfile(root/"LICENSE",dest/"LICENSE")
shutil.copyfile(Path(__file__).with_name("Portable.txt"),dest/"README.txt")
shutil.copyfile(root/"third_party/meshoptimizer/LICENSE.md",dest/"licenses/meshoptimizer.md")
if "--prepare" in sys.argv:
    sys.exit(0)
# Install stable-ABI wheels for the embedded interpreter, not the build host.
site = dest/"python/Lib/site-packages"
with tempfile.TemporaryDirectory() as tmp:
    subprocess.run([sys.executable, "-m", "pip", "install", "--target", tmp,
                    "--disable-pip-version-check", "--no-compile", "--only-binary=:all:",
                    "--platform", "win_amd64", "--implementation", "cp", "--python-version", "3.14",
                    "etcpak==0.9.15", "texture2ddecoder==1.0.6", "archspec==0.2.9"], check=True)
    for package in ("etcpak", "texture2ddecoder", "archspec"):
        shutil.copytree(Path(tmp)/package, site/package, dirs_exist_ok=True)
        info, = Path(tmp).glob(package+"-*.dist-info")
        for license_file in info.glob("LICENSE*"):
            shutil.copyfile(license_file, dest/"licenses"/(package+"-"+license_file.name+".txt"))
subprocess.run([dest/"python/python.exe", "-I", "-B", "-c",
                "import maps110; maps110.encode(maps110.np.zeros((8,8),'uint16'), True)"], check=True)
if (dest/"bin/ffmpeg.exe").exists() and not (dest/"licenses/ffmpeg.txt").is_file():
    sys.exit("Include the FFmpeg license and build/source information in licenses/ffmpeg.txt")
for n in ("bin/osk-tex.exe","bin/osk-audio.exe","OpenSK.exe","python/python.exe","bin/osk-maps.exe","bin/osk-light95.exe","bin/osk-ctr.exe","bin/osk-hud.exe","bin/osk-world.exe",
          "bin/osk-skin95.exe","bin/osk-batch.exe","bin/osk-pvs.exe","bin/osk-collision.exe","bin/osk-worldmap.exe","bin/osk-navmesh.exe","bin/osk-navroute.exe"):
    if not (dest/n).is_file():
        sys.exit("Missing "+n)
archive = root/"build/OpenSK-3DS-Windows-x64.zip"
with zipfile.ZipFile(archive,"w",compression=zipfile.ZIP_DEFLATED,compresslevel=5) as z:
    for path in sorted(dest.rglob("*")):
        rel=path.relative_to(dest)
        if not path.is_file() or "__pycache__" in rel.parts or rel.as_posix()=="lists/combined58.txt":
            continue
        if rel.parts[0] not in ("OpenSK.exe","LICENSE","licenses","scripts","python","bin","lists","README.txt"):
            continue
        if path.suffix.lower() in (".osk",".oswz",".bsa",".esm",".dds",".nif",".sav"):
            raise ValueError(path)
        z.write(path,Path("OpenSK-3DS")/rel)
with archive.open("rb") as f:
    print(archive,archive.stat().st_size,hashlib.file_digest(f,"sha256").hexdigest())
