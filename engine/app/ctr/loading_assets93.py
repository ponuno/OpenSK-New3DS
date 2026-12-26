"""Build CTR loading-screen assets from the local Skyrim LE install.

Outputs (all under build/loading93 by default):
  menu_meshes.osk   OSKP pak: the existing 31 magic-menu models copied byte-for-byte
                    from build/magic88/menu_meshes.osk, merged with the 218 unique
                    LSCR screen models converted from Skyrim.esm/Update.esm.
  maps58.bin/.idx   Existing build/ctr93/list93.txt texture map plus every texture
                    referenced by the LSCR meshes, indexed by index58.py.
  screens.txt       Sorted unique LSCR model paths from osk-uirec.
  list_maps58.txt   Base list93 entries in their original order, then new loading
                    texture paths sorted.
  report.json/txt   Tested counts, hashes, validation and exact staging notes.

Uses the existing WSL host tools (build/host/tools/oskc + build/ctr51/osk-maps)
or the native Windows portable tools (build/portable93/bin/*.exe). Writes only
inside the selected output directory; never touches SD, Azahar or game data.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DEFAULT_OUT = ROOT / "build/loading93"
DEFAULT_DATA = Path(r"C:\Program Files (x86)\Steam\steamapps\common\Skyrim\Data")

OSKP_MAGIC = 0x504B534F
OSKP_HEADER = struct.Struct("<IHHIIQQQI")
OSKP_RECORD = struct.Struct("<QQIIHHI")
OSKM_MAGIC = 0x4D4B534F
OSKM_HEADER = struct.Struct("<IHHIIHHHH")
MAPS_HEADER = struct.Struct("<QIII")
MAPS_RECORD = struct.Struct("<QIHHI")

OSK_VF_STATIC = 1
OSK_VF_STATIC_NM = 2

OSK_SUBMESH_BILLBOARD = 1 << 0
OSK_SUBMESH_ANIMATED = 1 << 1
OSK_SUBMESH_SKIN_BAKED = 1 << 2
OSK_SUBMESH_WEAPON_BLOOD = 1 << 4

OSK_MESH_F_LODS = 0x0002
OSK_MESH_F_MATANIM = 0x0004
OSK_MESH_F_BILLBOARDS = 0x0010

MATERIAL_FLAG_NAMES = {
    1 << 0: "ALPHA_TEST",
    1 << 1: "ALPHA_BLEND",
    1 << 2: "TWO_SIDED",
    1 << 3: "VERTEX_COLOR",
    1 << 4: "VERTEX_ALPHA",
    1 << 5: "NORMAL_MAP",
    1 << 6: "GLOW",
    1 << 7: "ENV_MAP",
    1 << 9: "EFFECT",
    1 << 11: "DECAL",
    1 << 12: "NO_ZWRITE",
    1 << 18: "EFFECT_FALLOFF",
    1 << 19: "SOFT_EFFECT",
    1 << 21: "PALETTE_COLOR",
    1 << 22: "PALETTE_ALPHA",
    1 << 25: "SHADER_ANIM",
}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def rel(path: Path) -> str:
    try:
        return path.resolve().relative_to(ROOT).as_posix()
    except ValueError:
        return str(path)


def resolve_data(data: Path) -> Path:
    data = data.expanduser().resolve()
    if (data / "Data/Skyrim.esm").is_file():
        data = data / "Data"
    if not (data / "Skyrim.esm").is_file():
        raise ValueError(f"Skyrim.esm not found in Data directory: {data}")
    return data


def wsl_path(path: Path) -> str:
    """Windows absolute path -> WSL /mnt/<drive>/... path."""
    p = path.resolve()
    if os.name != "nt":
        return p.as_posix()
    drive = p.drive
    if len(drive) != 2 or drive[1] != ":":
        raise ValueError(f"cannot map path into WSL: {p}")
    return "/mnt/" + drive[0].lower() + "/" + p.as_posix()[3:]


class Runner:
    def __init__(self, mode: str):
        self.cwd = ROOT
        native_bin = ROOT / "build/portable93/bin"
        native = {
            "uirec": native_bin / "osk-uirec.exe",
            "mesh": native_bin / "osk-mesh.exe",
            "maps": native_bin / "osk-maps.exe",
        }
        if os.name != "nt":
            if mode == "native":
                raise ValueError("native runner is for Windows")
            self.name = "wsl"
            self.kind = "direct"
            self.tools = {
                "uirec": ROOT / "build/host/tools/oskc/osk-uirec",
                "mesh": ROOT / "build/host/tools/oskc/osk-mesh",
                "maps": ROOT / "build/ctr51/osk-maps",
            }
        elif mode == "native" or (mode == "auto" and all(p.is_file() for p in native.values())):
            self.name = "native"
            self.kind = "windows"
            self.tools = native
        else:
            self.name = "wsl"
            self.kind = "wsl"
            self.tools = {
                "uirec": Path("build/host/tools/oskc/osk-uirec"),
                "mesh": Path("build/host/tools/oskc/osk-mesh"),
                "maps": Path("build/ctr51/osk-maps"),
            }
        if self.kind == "windows":
            missing = [str(p) for p in self.tools.values() if not p.is_file()]
        else:
            missing = [str(ROOT / p) for p in self.tools.values() if not (ROOT / p).is_file()]
        if missing:
            raise ValueError("missing converter tool(s): " + ", ".join(missing))

    def arg_path(self, p: Path, *, data: bool = False) -> str:
        if self.name == "native":
            return str(p if data else p.resolve())
        if data:
            return wsl_path(p)
        # Every non-data path is inside the repository/output directory.
        return rel(p)

    def run(self, tool: str, args: list[str], log_path: Path | None = None) -> str:
        exe = self.tools[tool]
        if self.kind == "windows":
            cmd = [str(exe), *args]
        elif self.kind == "wsl":
            cmd = ["wsl.exe", "--exec", exe.as_posix(), *args]
        else:
            cmd = [exe.as_posix(), *args]
        proc = subprocess.run(cmd, cwd=self.cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        text = (proc.stdout + proc.stderr).decode("utf-8", errors="replace")
        if log_path is not None:
            log_path.parent.mkdir(parents=True, exist_ok=True)
            log_path.write_text(text, encoding="utf-8", newline="\n")
        if proc.returncode != 0:
            raise RuntimeError(f"{tool} failed with exit {proc.returncode}:\n{text}")
        return text


def read_oskp(path: Path) -> dict:
    blob = path.read_bytes()
    if len(blob) < 64:
        raise ValueError(f"{path}: too short for OSKP header")
    magic, version, header_size, count, flags, toc, names_off, names_size, build = \
        OSKP_HEADER.unpack_from(blob, 0)
    if magic != OSKP_MAGIC or version != 1 or header_size != 64:
        raise ValueError(f"{path}: not an OSKP v1 pak ({magic:#x}, v{version}, h{header_size})")
    if flags != 0 or toc + count * OSKP_RECORD.size > len(blob):
        raise ValueError(f"{path}: invalid OSKP table")
    names = blob[names_off:names_off + names_size] if names_off else b""
    entries = {}
    for i in range(count):
        key, off, size, raw, typ, fl, noff = OSKP_RECORD.unpack_from(blob, toc + i * 32)
        if not key or key >> 63 or key in entries:
            raise ValueError(f"{path}: invalid/duplicate key {key:#x}")
        if off < 64 or off + size > len(blob):
            raise ValueError(f"{path}: entry {key:#x} outside file")
        if noff == 0xFFFFFFFF:
            name = ""
        else:
            end = names.find(b"\0", noff)
            if noff >= len(names) or end < 0:
                raise ValueError(f"{path}: bad name for key {key:#x}")
            name = names[noff:end].decode("utf-8")
        entries[key] = {"name": name, "data": blob[off:off + size], "raw": raw, "type": typ, "flags": fl}
    return {"build": build, "entries": entries}


def write_oskp(path: Path, paks: list[dict]) -> None:
    merged = {}
    build = 0
    for pak in paks:
        build ^= pak["build"]
        for key, e in pak["entries"].items():
            merged[key] = e  # later paks win, matching scripts/convert_all.py merge_paks
    keys = sorted(merged)
    body = bytearray()
    off = 64
    toc = []
    names = bytearray(b"\0")
    for key in keys:
        e = merged[key]
        pad = (-off) % 64
        body += b"\0" * pad
        off += pad
        noff = 0xFFFFFFFF
        if e["name"]:
            noff = len(names)
            names += e["name"].encode("utf-8") + b"\0"
        toc.append(OSKP_RECORD.pack(key, off, len(e["data"]), e["raw"], e["type"], e["flags"], noff))
        body += e["data"]
        off += len(e["data"])
    pad = (-off) % 64
    body += b"\0" * pad
    off += pad
    toc = b"".join(toc)
    hdr = OSKP_HEADER.pack(OSKP_MAGIC, 1, 64, len(keys), 0, off, off + len(toc), len(names), build)
    path.write_bytes(hdr + b"\0" * (64 - len(hdr)) + body + toc + names)


def inspect_oskm(payload: bytes, path: str, stats: dict) -> None:
    if len(payload) < 112:
        raise ValueError(f"{path}: OSKM payload too short")
    magic, version, vfmt, vc, ic, sc, mc, stride, flags = OSKM_HEADER.unpack_from(payload, 0)
    if magic != OSKM_MAGIC or version != 1:
        raise ValueError(f"{path}: bad OSKM header {magic:#x} v{version}")
    if vfmt not in (OSK_VF_STATIC, OSK_VF_STATIC_NM):
        raise ValueError(f"{path}: unsupported vertex format {vfmt}")
    want_stride = 20 if vfmt == OSK_VF_STATIC else 24
    if stride != want_stride or not sc or not mc or ic % 3:
        raise ValueError(f"{path}: invalid OSKM counts (stride {stride}, sub {sc}, mat {mc}, idx {ic})")
    sub_off, mat_off, vert_off, idx_off, _res0, _res1 = struct.unpack_from("<IIIIII", payload, 88)
    if (sub_off & 15 or mat_off & 15 or vert_off & 15 or idx_off & 15 or
            sub_off + sc * 36 > len(payload) or mat_off + mc * 112 > len(payload) or
            vert_off + vc * stride > len(payload) or idx_off + ic * 2 > len(payload)):
        raise ValueError(f"{path}: OSKM section out of range")
    stats["vertices"] += vc
    stats["triangles"] += ic // 3
    stats["submeshes"] += sc
    stats["materials"] += mc
    stats["vertex_formats"]["STATIC" if vfmt == OSK_VF_STATIC else "STATIC_NM"] += 1
    stats["mesh_flags"]["LODS"] += bool(flags & OSK_MESH_F_LODS)
    stats["mesh_flags"]["MATANIM"] += bool(flags & OSK_MESH_F_MATANIM)
    stats["mesh_flags"]["BILLBOARDS"] += bool(flags & OSK_MESH_F_BILLBOARDS)
    for i in range(sc):
        sf = struct.unpack_from("<H", payload, sub_off + i * 36 + 18)[0]
        if sf & OSK_SUBMESH_BILLBOARD:
            stats["submesh_flags"]["BILLBOARD"] += 1
        if sf & OSK_SUBMESH_ANIMATED:
            stats["submesh_flags"]["ANIMATED"] += 1
        if sf & OSK_SUBMESH_SKIN_BAKED:
            stats["submesh_flags"]["SKIN_BAKED"] += 1
        if sf & OSK_SUBMESH_WEAPON_BLOOD:
            stats["submesh_flags"]["WEAPON_BLOOD"] += 1
    for i in range(mc):
        mf = struct.unpack_from("<I", payload, mat_off + i * 112 + 40)[0]
        for bit, name in MATERIAL_FLAG_NAMES.items():
            if mf & bit:
                stats["material_flags"][name] += 1


def empty_mesh_stats() -> dict:
    return {
        "vertices": 0,
        "triangles": 0,
        "submeshes": 0,
        "materials": 0,
        "vertex_formats": {"STATIC": 0, "STATIC_NM": 0},
        "mesh_flags": {"LODS": 0, "MATANIM": 0, "BILLBOARDS": 0},
        "submesh_flags": {"BILLBOARD": 0, "ANIMATED": 0, "SKIN_BAKED": 0, "WEAPON_BLOOD": 0},
        "material_flags": {name: 0 for _, name in sorted(MATERIAL_FLAG_NAMES.items())},
    }


def validate_index(bin_path: Path, idx_path: Path) -> dict:
    raw = idx_path.read_bytes()
    if len(raw) < 4:
        raise ValueError(f"{idx_path}: too short")
    count = struct.unpack_from("<I", raw, 0)[0]
    if len(raw) != 4 + count * MAPS_RECORD.size:
        raise ValueError(f"{idx_path}: unexpected size {len(raw)} for {count} records")
    bin_size = bin_path.stat().st_size
    seen = set()
    rgb = 0
    with bin_path.open("rb") as f:
        bin_count = struct.unpack("<I", f.read(4))[0]
        if bin_count != count:
            raise ValueError(f"maps bin count {bin_count} != index count {count}")
        for i in range(count):
            key, off, w, h, is565 = MAPS_RECORD.unpack_from(raw, 4 + i * 20)
            if not key or key >> 63 or key in seen:
                raise ValueError(f"{idx_path}: invalid/duplicate key at {i}")
            if is565 not in (0, 1) or not (8 <= w <= 128 and 8 <= h <= 128) or (w & (w - 1)) or (h & (h - 1)):
                raise ValueError(f"{idx_path}: bad record {i}")
            hdr = f.read(20)
            if len(hdr) != 20:
                raise ValueError(f"maps bin truncated at record {i}")
            hk, hw, hh, hrgb = MAPS_HEADER.unpack(hdr)
            if (hk, hw, hh, hrgb) != (key, w, h, is565):
                raise ValueError(f"maps bin/index mismatch at record {i}: {(hk, hw, hh, hrgb)} vs {(key, w, h, is565)}")
            if f.tell() != off:
                raise ValueError(f"{idx_path}: record {i} offset {off} != {f.tell()}")
            f.seek(w * h * 2, 1)
            seen.add(key)
            rgb += is565
        if f.tell() != bin_size:
            raise ValueError(f"maps bin {bin_size} != indexed end {f.tell()}")
    return {"textures": count, "rgb565": rgb, "rgba4": count - rgb, "keys": seen}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", type=Path, default=DEFAULT_DATA, help="Skyrim LE Data directory")
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT, help="output directory (default build/loading93)")
    ap.add_argument("--lang", default="Russian", help="plugin string language for osk-uirec")
    ap.add_argument("--runner", choices=("auto", "native", "wsl"), default="auto",
                    help="native Windows exes, WSL host tools, or auto")
    ap.add_argument("--spell-pak", type=Path, default=ROOT / "build/magic88/menu_meshes.osk",
                    help="existing magic menu pak whose entries are preserved verbatim")
    ap.add_argument("--base-list", type=Path, default=ROOT / "build/ctr93/list93.txt",
                    help="existing merged texture list (preserved in order)")
    ap.add_argument("--base-maps", type=Path, default=ROOT / "build/ctr93/maps93.bin",
                    help="existing baked maps binary for prefix-preservation check (optional)")
    ap.add_argument("--threads", type=int, default=5)
    args = ap.parse_args()

    data = resolve_data(args.data)
    out = args.out.expanduser().resolve()
    work = out / "work"
    screens_dir = work / "screens"
    work.mkdir(parents=True, exist_ok=True)
    screens_dir.mkdir(parents=True, exist_ok=True)

    spell_pak_path = args.spell_pak.expanduser().resolve()
    base_list_path = args.base_list.expanduser().resolve()
    base_maps_path = args.base_maps.expanduser().resolve()
    for p in (spell_pak_path, base_list_path):
        if not p.is_file():
            raise ValueError(f"required input missing: {p}")
    runner = Runner(args.runner)
    print(f"loading_assets93: runner={runner.name} data={data} out={out}", flush=True)

    # 1. Read the LSCR screen models through osk-uirec exactly as convert_all.py does.
    uirec_pak = work / "ui_records.osk"
    items_path = work / "items.txt"
    uirec_text = runner.run("uirec", [
        "--lang", args.lang,
        "--data", runner.arg_path(data, data=True),
        "--out", runner.arg_path(uirec_pak),
        "--models", runner.arg_path(items_path),
    ], work / "uirec.log")
    screens = sorted({
        line[7:].strip().lower().replace("\\", "/")
        for line in uirec_text.splitlines()
        if line.startswith("screen ") and line[7:].strip()
    })
    if not screens:
        raise RuntimeError("osk-uirec reported no screen models")
    screens_path = out / "screens.txt"
    screens_path.write_text("\n".join(screens) + "\n", encoding="ascii", newline="\n")

    # 2. Convert the LSCR models with the same options Vita convert_all.py uses for screens.
    screens_pak_path = screens_dir / "loading_screens.osk"
    mesh_text = runner.run("mesh", [
        "--outdir", runner.arg_path(screens_dir),
        "--data", runner.arg_path(data, data=True),
        "--list", runner.arg_path(screens_path),
        "--node-pose-list", runner.arg_path(screens_path),
        "--out", runner.arg_path(screens_pak_path),
        "--report", runner.arg_path(screens_dir / "meshes_report"),
        "--threads", str(args.threads),
    ], work / "mesh.log")
    mesh_report = json.loads((screens_dir / "meshes_report.json").read_text(encoding="utf-8"))
    summary = mesh_report["summary"]
    if (summary["requested"] != len(screens) or summary["converted"] != len(screens) or
            summary["failed"] or summary["missing"] or summary["no_static_geometry"]):
        raise RuntimeError(f"osk-mesh incomplete for screens: {summary}")
    screens_pak = read_oskp(screens_pak_path)
    if len(screens_pak["entries"]) != len(screens):
        raise RuntimeError(f"screen pak has {len(screens_pak['entries'])} entries, expected {len(screens)}")

    # 3. Merge the screen models with the existing spell pak, preserving spell entries exactly.
    spell_pak = read_oskp(spell_pak_path)
    if not spell_pak["entries"]:
        raise ValueError(f"spell pak is empty: {spell_pak_path}")
    overlap = sorted(set(spell_pak["entries"]) & set(screens_pak["entries"]))
    merged_path = work / "menu_meshes.osk"
    books = sorted({line[5:].strip().lower().replace("\\","/") for line in uirec_text.splitlines() if line.startswith("book ")})
    props, refs = [], []
    for kind, paths in (
        ("lock", ["meshes/interface/lockpicking/lockpick"+part+"01.nif" for part in ("","lock","shiv","skeletonkey")]),
        ("book", [p for p in books if "/note" not in p]),
        ("note", [p for p in books if "/note" in p]),
    ):
        folder = work/kind
        folder.mkdir(exist_ok=True)
        listing, pak = folder/"list.txt", folder/"props.osk"
        listing.write_text("\n".join(paths)+"\n", encoding="ascii", newline="\n")
        base = f"meshes/clutter/books/{kind}01/"
        pose = [] if kind=="lock" else ["--pose",base+"character assets/skeleton.hkx",base+f"animations/{kind}open.hkx"]
        runner.run("mesh", ["--outdir",runner.arg_path(folder),"--data",runner.arg_path(data,data=True),
                   "--list",runner.arg_path(listing),"--out",runner.arg_path(pak),*pose],folder/"convert.log")
        props.append(read_oskp(pak))
        if len(props[-1]["entries"])!=len(paths):
            raise RuntimeError(f"Incomplete {kind} conversion: {len(props[-1]['entries'])}/{len(paths)}")
        refs.extend((folder/"textures_referenced.txt").read_text().splitlines())
    write_oskp(merged_path, [screens_pak, *props, spell_pak])
    merged = read_oskp(merged_path)
    for key, spell in spell_pak["entries"].items():
        got = merged["entries"].get(key)
        if got is None or any(got[k] != spell[k] for k in ("name", "data", "raw", "type", "flags")):
            raise RuntimeError(f"existing spell entry not preserved: {spell['name'] or hex(key)}")
    final_entries = merged["entries"]
    expected_count = len(set().union(*(p["entries"] for p in [spell_pak,screens_pak,*props])))
    if len(final_entries) != expected_count:
        raise RuntimeError(f"merged pak has {len(final_entries)} entries, expected {expected_count}")
    screen_names = {e["name"] for e in screens_pak["entries"].values()}
    if not set(screens).issubset(screen_names):
        raise RuntimeError("not every LSCR screen model was converted into the screen pak")
    screens_stats = empty_mesh_stats()
    spells_stats = empty_mesh_stats()
    props_stats = empty_mesh_stats()
    for key, e in final_entries.items():
        dst = spells_stats if key in spell_pak["entries"] else screens_stats
        if any(key in p["entries"] for p in props):
            dst = props_stats
        inspect_oskm(e["data"], e["name"] or hex(key), dst)
    menu_out = out / "menu_meshes.osk"
    os.replace(merged_path, menu_out)

    # 4. Build the merged maps list: existing list93 lines first, then new loading references.
    base_lines = [line.strip() for line in base_list_path.read_text(encoding="utf-8", errors="replace").splitlines()
                  if line.strip()]
    loading_ref_path = screens_dir / "textures_referenced.txt"
    loading_refs = sorted({line.strip().lower() for line in
                           loading_ref_path.read_text(encoding="utf-8", errors="replace").splitlines()+refs
                           if line.strip()})
    seen = {line.lower() for line in base_lines}
    extra = [line for line in loading_refs if line not in seen]
    merged_list_path = out / "list_maps58.txt"
    merged_list_path.write_text("\n".join(base_lines + extra) + "\n", encoding="utf-8", newline="\n")

    # 5. Bake maps58.bin (existing prefix byte-identical to maps93.bin) and index it with index58.py.
    maps_bin_work = work / "maps58.bin"
    maps_text = runner.run("maps", [
        runner.arg_path(data, data=True),
        runner.arg_path(merged_list_path),
        runner.arg_path(maps_bin_work),
    ], work / "maps.log")
    maps_summary = next((line for line in reversed(maps_text.splitlines())
                         if re.match(r"^maps: \d+ textures\b", line.strip())), "").strip()
    if not maps_bin_work.is_file() or maps_bin_work.stat().st_size <= 4:
        raise RuntimeError("osk-maps produced no maps58.bin")
    base_prefix_ok = None
    if base_maps_path.is_file():
        base_blob = base_maps_path.read_bytes()
        new_blob = maps_bin_work.read_bytes()
        base_prefix_ok = len(new_blob) >= len(base_blob) and new_blob[4:len(base_blob)] == base_blob[4:]
        if not base_prefix_ok:
            raise RuntimeError(f"merged maps prefix differs from existing {base_maps_path}")
    maps_idx_work = work / "maps58.idx"
    index_proc = subprocess.run(
        [sys.executable, str(ROOT / "engine/app/ctr/index58.py"), str(maps_bin_work), str(maps_idx_work)],
        cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    (work / "index.log").write_text(index_proc.stdout, encoding="utf-8", newline="\n")
    if index_proc.returncode != 0:
        raise RuntimeError("index58.py failed:\n" + index_proc.stdout)
    index_stats = validate_index(maps_bin_work, maps_idx_work)
    maps_bin_out = out / "maps58.bin"
    maps_idx_out = out / "maps58.idx"
    os.replace(maps_bin_work, maps_bin_out)
    os.replace(maps_idx_work, maps_idx_out)

    # 6. Report tested counts, hashes and exact staging.
    # Recompute the loading-key presence report using the same FNV key as osk_path_key.
    def osk_path_key(path: str) -> int:
        h = 0xCBF29CE484222325
        for c in path.encode("ascii", "replace"):
            h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
        return h & 0x7FFFFFFFFFFFFFFF
    indexed_keys = index_stats["keys"]
    ui_records_path = ROOT / "build/ctr93/core/ui_records.osk"
    ui_records_stage = ("existing ui_records.osk -> sdmc:/3ds/OpenSK58/ui_records.osk")
    if ui_records_path.is_file():
        ui_records_stage += f" ({rel(ui_records_path)}, SHA-256 {sha256(ui_records_path)})"
    loading_tex_report = {
        "referenced_lines": len(loading_refs),
        "normal_maps": sum(1 for p in loading_refs if p.endswith("_n.dds")),
        "derived_or_subsurface": sum(1 for p in loading_refs if "|" in p),
        "new_list_lines_not_in_base": len(extra),
        "new_indexed_textures": sum(1 for p in extra if osk_path_key(p) in indexed_keys and
                                    not p.endswith("_n.dds") and "|" not in p),
        "referenced_non_normal_missing_from_index": sorted(
            p for p in loading_refs
            if not p.endswith("_n.dds") and "|" not in p and osk_path_key(p) not in indexed_keys
        ),
    }
    report = {
        "script": rel(Path(__file__)),
        "runner": runner.name,
        "data": str(data),
        "output": rel(out),
        "language": args.lang,
        "lscr": {
            "unique_screen_models": len(screens),
            "uirec_models_line": next((l for l in reversed(uirec_text.splitlines())
                                       if " models " in l), ""),
        },
        "menu_meshes": {
            "path": rel(menu_out),
            "bytes": menu_out.stat().st_size,
            "sha256": sha256(menu_out),
            "entries": len(final_entries),
            "spell_models_preserved": len(spell_pak["entries"]),
            "spell_entries_byte_identical": True,
            "spell_keys_overlap_lscr": len(overlap),
            "lscr_models_converted": len(screens_pak["entries"]),
            "lscr_conversion_summary": summary,
            "lscr_matanim": mesh_report.get("matanim", {}),
            "spells": spells_stats,
            "lscr": screens_stats,
            "props": props_stats,
            "prop_counts": dict(zip(("locks","books","notes"),(len(p["entries"]) for p in props))),
            "total": {
                k: sum(group[k] for group in (spells_stats,screens_stats,props_stats))
                for k in ("vertices","triangles","submeshes","materials")
            },
        },
        "maps": {
            "bin_path": rel(maps_bin_out),
            "idx_path": rel(maps_idx_out),
            "bin_bytes": maps_bin_out.stat().st_size,
            "bin_sha256": sha256(maps_bin_out),
            "idx_bytes": maps_idx_out.stat().st_size,
            "idx_sha256": sha256(maps_idx_out),
            "textures": index_stats["textures"],
            "rgb565": index_stats["rgb565"],
            "rgba4": index_stats["rgba4"],
            "base_list_lines": len(base_lines),
            "appended_list_lines": len(extra),
            "merged_list_lines": len(base_lines) + len(extra),
            "base_maps_prefix_byte_identical": base_prefix_ok,
            "maps_summary": maps_summary,
            "loading_textures": loading_tex_report,
        },
        "staging": {
            "menu_meshes": f"copy {rel(menu_out)} -> sdmc:/3ds/OpenSK58/menu_meshes.osk",
            "maps_bin": f"copy {rel(maps_bin_out)} -> sdmc:/3ds/OpenSK58/maps58.bin",
            "maps_idx": f"copy {rel(maps_idx_out)} -> sdmc:/3ds/OpenSK58/maps58.idx",
            "ui_records": ui_records_stage,
        },
    }
    report_json = out / "report.json"
    report_json.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n",
                           encoding="utf-8", newline="\n")
    mm = report["menu_meshes"]
    mp = report["maps"]
    text = f"""loading_assets93 report
=======================
runner: {runner.name}
data: {data}
out: {out}
language: {args.lang}

LSCR models
  unique screen models from osk-uirec: {len(screens)}
  converted (node-pose-list): {len(screens_pak['entries'])} / {len(screens)} (failed {summary['failed']}, missing {summary['missing']}, no-static-geometry {summary['no_static_geometry']})

menu_meshes.osk
  path: {rel(menu_out)}
  bytes: {mm['bytes']}
  sha256: {mm['sha256']}
  entries: {mm['entries']} unique; {mm['spell_models_preserved']} existing spell (byte-identical), {mm['lscr_models_converted']} LSCR, {mm['prop_counts']} (shared entries: {sum(mm['prop_counts'].values())+mm['spell_models_preserved']+mm['lscr_models_converted']-mm['entries']})
  totals: vertices {mm['total']['vertices']}, triangles {mm['total']['triangles']}, submeshes {mm['total']['submeshes']}, materials {mm['total']['materials']}
  spells: vertices {spells_stats['vertices']}, triangles {spells_stats['triangles']}, formats {spells_stats['vertex_formats']}
  LSCR:   vertices {screens_stats['vertices']}, triangles {screens_stats['triangles']}, formats {screens_stats['vertex_formats']}
  LSCR submesh flags: {screens_stats['submesh_flags']}
  LSCR material flags: {screens_stats['material_flags']}
  LSCR mesh flags: {screens_stats['mesh_flags']}
  LSCR material animation: {mm['lscr_matanim']}

maps58.bin / maps58.idx
  bin: {rel(maps_bin_out)} ({mp['bin_bytes']} bytes) sha256 {mp['bin_sha256']}
  idx: {rel(maps_idx_out)} ({mp['idx_bytes']} bytes) sha256 {mp['idx_sha256']}
  textures: {mp['textures']} ({mp['rgb565']} RGB565, {mp['rgba4']} RGBA4)
  list: {len(base_lines)} base list93 lines + {len(extra)} new loading lines = {len(base_lines) + len(extra)}
  base maps prefix byte-identical: {base_prefix_ok}
  loading refs: {loading_tex_report['referenced_lines']} lines, {loading_tex_report['normal_maps']} normal, {loading_tex_report['derived_or_subsurface']} derived/subsurface, {loading_tex_report['new_indexed_textures']} new indexed textures
  missing referenced non-normal textures: {loading_tex_report['referenced_non_normal_missing_from_index']}
  maps tool: {maps_summary}

Exact staging (no files were written to SD/Azahar)
  1. Back up any existing files on the target (CLAUDE.md).
  2. {report['staging']['ui_records']}
  3. {report['staging']['menu_meshes']}
  4. {report['staging']['maps_bin']}
  5. {report['staging']['maps_idx']}
  Copy maps58.bin and maps58.idx together; a mismatched pair fails load_maps.
"""
    (out / "report.txt").write_text(text, encoding="utf-8", newline="\n")
    print(text, flush=True)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (ValueError, OSError, RuntimeError) as exc:
        sys.exit(f"loading_assets93: {exc}")
