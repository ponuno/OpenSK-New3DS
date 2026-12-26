"""Stage Test 93 in Azahar, or publish the verified set to the New 3DS SD."""
import hashlib
import os
from pathlib import Path
import shutil
import sys
from pack93 import payloads

root = Path(__file__).resolve().parents[3]
build = root / "build/ctr93"
app = root / "build/ctr-shared"
az = Path(os.environ["APPDATA"]) / "Azahar/sdmc"
if len(sys.argv) not in (2,3) or sys.argv[1] not in ("azahar","sd"):
    sys.exit("usage: stage93.py azahar|sd [converter-output]")
hardware = sys.argv[1] == "sd"
base = Path("D:/") if hardware else az
target = base / "3ds/OpenSK58"
backup = build / ("backup-sd" if hardware else "backup-azahar")

def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()

def copy(src, dst, sha):
    if dst.exists() and digest(dst) == sha:
        return
    temp = dst.with_name(dst.name + ".stage93")
    with src.open("rb") as fi, temp.open("wb") as fo:
        shutil.copyfileobj(fi, fo, 1024*1024)
        fo.flush()
        os.fsync(fo.fileno())
    if digest(temp) != sha:
        raise IOError(temp)
    os.replace(temp, dst)
    if digest(dst) != sha:
        raise IOError(dst)

files = {name:path for group in payloads(build).values() for name,path in group.items()}
if not files["oct94.bin"].is_file():
    del files["oct94.bin"]  # existing Test 93 build with a legacy atlas
for name in ("menu_meshes.osk","maps58.bin","maps58.idx"):
    files[name]=root/"build/loading93"/name
if len(sys.argv)==3:
    sys.path.insert(0,str(root/"scripts"))
    from convert_all import UI_MOVIES
    export=Path(sys.argv[2])
    entries=set((export/"OpenSK58.sha256").read_text().splitlines())
    lod=export/"OpenSK58/oct94.bin"
    if lod.is_file():
        if f"{digest(lod)}  oct94.bin" not in entries:
            sys.exit("Unverified oct94.bin")
        files["oct94.bin"]=lod
    for movie in UI_MOVIES:
        name=movie+".oswz"
        src=export/"OpenSK58"/name
        if f"{digest(src)}  {name}" not in entries:
            sys.exit(f"Unverified UI file: {name}")
        files[name]=src
if not (target/"world_tamriel.osk").is_file():
    sys.exit(f"Missing base install: {target}")
if hardware:
    files["OpenSK93.cia"] = app/"OpenSK93.cia"
    if not (base/"cias").is_dir():
        sys.exit("Missing CIA directory")
    if (app/"verified93.sha256").read_text().strip() != digest(files["OpenSK93.cia"]):
        sys.exit("Run the current build in Azahar first")
hashes = {n:digest(p) for n,p in files.items()}
for n,p in files.items():
    if not p.stat().st_size:
        raise ValueError(p)
    if hardware and not n.endswith(".cia") and digest(az/"3ds/OpenSK58"/n) != hashes[n]:
        sys.exit(f"Azahar copy differs: {n}")
backup.mkdir(parents=True, exist_ok=True)
dest = {n:(base/"cias" if n.endswith(".cia") else target)/n for n in files}
original = {}
for n,dst in dest.items():
    if not dst.exists():
        continue
    before = digest(dst)
    if before == hashes[n]:
        continue
    saved = backup/n
    if saved.exists() and digest(saved) != before:
        saved = backup/before/n
        saved.parent.mkdir(exist_ok=True)
    copy(dst,saved,before)
    original[saved.relative_to(backup).as_posix()] = before
if original:
    manifest = "".join(f"{h}  {n}\n" for n,h in original.items())
    ident = hashlib.sha256(manifest.encode()).hexdigest()[:16]
    (backup/f"before-{ident}.sha256").write_text(manifest, encoding="utf-8")
for n,p in files.items():
    copy(p,dest[n],hashes[n])
    print(hashes[n], n)
(build/f"{sys.argv[1]}93.sha256").write_text("".join(f"{h}  {n}\n" for n,h in hashes.items()))
