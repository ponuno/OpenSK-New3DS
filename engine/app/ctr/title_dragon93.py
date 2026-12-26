"""Render the original Skyrim LE title dragon (meshes/interface/logo/logo.nif).

Sources, in order:
  * a `meshes/interface/logo/logo.nif` OSKM entry inside the Azahar
    `3ds/OpenSK58/menu_meshes.osk` pack, when that pack carries one;
  * otherwise the untouched NIF from `Skyrim - Meshes.bsa` (Update.bsa may
    override it), parsed here; and
  * the material's original DDS textures (`logo02_d.dds`, `logo02_n.dds`)
    from `Skyrim - Textures.bsa` (Update.bsa / loose Data files may override),
    decoded here.

Nothing is traced, painted or substituted: geometry, UVs, vertex colours,
normal map, diffuse map and material constants all come from those files.
The renderer is an orthographic front view along -Y (the orientation of the
official emblem, dragon head facing right), with Blinn-Phong lighting using
the NIF's own specular colour / glossiness and a supersampled z-buffer.

Usage:
    python engine/app/ctr/title_dragon93.py [--data DATA_DIR] [--out PNG]
                                           [--height 1024] [--ssaa 3]

Output defaults to build/ctr93/dragon93.png (RGBA, tightly cropped).
"""
from __future__ import annotations

import argparse
import hashlib
import io
import math
import os
import struct
import sys
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent.parent.parent
DEFAULT_OUT = ROOT / "build" / "ctr93" / "dragon93.png"
DEFAULT_DATA = Path("C:/Program Files (x86)/Steam/steamapps/common/Skyrim/Data")

NIF_PATH = "meshes/interface/logo/logo.nif"
TEXTURE_PATHS = {
    "diffuse": "textures/interface/objects/logo02_d.dds",
    "normal": "textures/interface/objects/logo02_n.dds",
}

# OSK material flags (shared/include/osk/mesh.h)
OSK_MAT_ALPHA_TEST = 1 << 0
OSK_MAT_ALPHA_BLEND = 1 << 1
OSK_MAT_TWO_SIDED = 1 << 2
OSK_MAT_VERTEX_COLOR = 1 << 3
OSK_MAT_NORMAL_MAP = 1 << 5
OSK_MAT_SPECULAR = 1 << 8


def log(*args) -> None:
    print(*args, flush=True)


def osk_path_key(path: str) -> int:
    """FNV-1a 64 path key used by OSK packages (top bit cleared)."""
    h = 0xCBF29CE484222325
    for c in path.replace("\\", "/").lower().encode("ascii"):
        h = ((h ^ c) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h & 0x7FFFFFFFFFFFFFFF


KNOWN_KEYS = {osk_path_key(p): p for p in TEXTURE_PATHS.values()}


# ---------------------------------------------------------------------------
# Material / mesh containers
# ---------------------------------------------------------------------------
@dataclass
class Material:
    diffuse_path: str
    normal_path: Optional[str]
    uv_offset: Tuple[float, float]
    uv_scale: Tuple[float, float]
    specular: Tuple[float, float, float]
    gloss: float
    alpha: float
    vertex_color: bool
    two_sided: bool
    specular_enabled: bool


@dataclass
class Mesh:
    positions: np.ndarray   # (N, 3) float64, object space (Skyrim units)
    normals: np.ndarray     # (N, 3) unit
    tangents: np.ndarray    # (N, 3) unit, dP/du
    bitangents: np.ndarray  # (N, 3) unit, dP/dv
    uvs: np.ndarray         # (N, 2) raw UVs, before material uv_scale/offset
    colors: np.ndarray      # (N, 3) vertex colour RGB, 0..1
    triangles: np.ndarray   # (M, 3) int32
    material: Material
    source: str


def normalize_rows(a: np.ndarray) -> np.ndarray:
    n = np.linalg.norm(a, axis=1, keepdims=True)
    return a / np.maximum(n, 1e-30)


def orthonormal_frame(normals: np.ndarray, t_in: np.ndarray, b_in: np.ndarray):
    """Gram-Schmidt the source frame: T = dP/du, B = dP/dv (tangent-space +Y
    is +V, which is how Skyrim's source Tangents/Bitangents are authored)."""
    n = normalize_rows(normals.astype(np.float64))
    t = t_in.astype(np.float64) - n * np.sum(t_in * n, axis=1, keepdims=True)
    tl = np.linalg.norm(t, axis=1, keepdims=True)
    bad_t = tl[:, 0] < 1e-8
    if bad_t.any():
        # Fallback only if a shape has no usable tangent at a vertex.
        helper = np.zeros_like(n)
        helper[:, 0] = 1.0
        alt = np.cross(n, helper)
        alt2 = np.cross(n, np.array([0.0, 0.0, 1.0]))
        alt[bad_t] = alt2[bad_t]
        t[bad_t] = alt[bad_t]
        tl = np.linalg.norm(t, axis=1, keepdims=True)
    t = t / np.maximum(tl, 1e-30)
    b = b_in.astype(np.float64) - n * np.sum(b_in * n, axis=1, keepdims=True)
    b = b - t * np.sum(b * t, axis=1, keepdims=True)
    bl = np.linalg.norm(b, axis=1, keepdims=True)
    bad_b = bl[:, 0] < 1e-8
    if bad_b.any():
        b[bad_b] = np.cross(n[bad_b], t[bad_b])
        bl = np.linalg.norm(b, axis=1, keepdims=True)
    b = b / np.maximum(bl, 1e-30)
    return n, t, b


# ---------------------------------------------------------------------------
# OSK package / OSKM reader (used when menu_meshes.osk contains the logo)
# ---------------------------------------------------------------------------
def read_osk_pack(path: Path) -> Dict[str, Tuple[int, int, int]]:
    """Return {normalised entry name: (offset, size, kind)} for an OSK pack."""
    data = path.read_bytes()
    magic, version = struct.unpack_from("<4sI", data, 0)
    if magic != b"OSKP":
        raise ValueError(f"{path}: not an OSKP package")
    count = struct.unpack_from("<I", data, 8)[0]
    toc = struct.unpack_from("<Q", data, 16)[0]
    names = struct.unpack_from("<Q", data, 24)[0]
    entries: Dict[str, Tuple[int, int, int]] = {}
    for i in range(count):
        key, off, size, raw, kind, _, name_off = struct.unpack_from("<QQIIHHI", data, toc + i * 32)
        if name_off != 0xFFFFFFFF:
            end = data.index(b"\0", names + name_off)
            name = data[names + name_off:end].decode("ascii", "replace").replace("\\", "/").lower()
            entries[name] = (off, size, kind)
    return entries


def mesh_from_oskm(data: bytes, base: int, size: int, source: str) -> Mesh:
    """Decode the single-material logo OSKM payload."""
    p = data[base:base + size]
    magic, version, vformat, vcount, icount, scount, mcount, stride, flags = struct.unpack_from("<4sHHIIHHHH", p, 0)
    if magic != b"OSKM" or version != 1:
        raise ValueError(f"{source}: unsupported OSKM header")
    if scount < 1 or mcount < 1:
        raise ValueError(f"{source}: empty OSKM mesh")
    bmin = struct.unpack_from("<3f", p, 24)
    bmax = struct.unpack_from("<3f", p, 36)
    scale = np.array(struct.unpack_from("<3f", p, 64), dtype=np.float64)
    bias = np.array(struct.unpack_from("<3f", p, 76), dtype=np.float64)
    sm_off, mat_off, vert_off, idx_off, res0, res1 = struct.unpack_from("<6I", p, 88)

    # Material 0
    mp = mat_off
    dkey, nkey, gkey, ekey, emkey, mflags, shclass, aref, bsrc, bdst = struct.unpack_from(
        "<5QI4B", p, mp)
    uv_off = struct.unpack_from("<2f", p, mp + 48)
    uv_scale = struct.unpack_from("<2f", p, mp + 56)
    emissive = struct.unpack_from("<4f", p, mp + 64)
    spec = struct.unpack_from("<4f", p, mp + 80)
    alpha, env_scale = struct.unpack_from("<2f", p, mp + 96)
    clamp_mode, effect_lighting, sky_object, sky_layer = struct.unpack_from("<4B", p, mp + 104)
    param_h = struct.unpack_from("<2H", p, mp + 108)

    def key_name(k: int, slot: str) -> Optional[str]:
        if k == 0:
            return None
        if k not in KNOWN_KEYS:
            raise ValueError(f"{source}: material {slot} key {k:#x} is not a known logo texture")
        return KNOWN_KEYS[k]

    diffuse_path = key_name(dkey, "diffuse")
    if diffuse_path is None:
        raise ValueError(f"{source}: logo material has no diffuse texture")
    normal_path = key_name(nkey, "normal")
    material = Material(
        diffuse_path=diffuse_path,
        normal_path=normal_path,
        uv_offset=(float(uv_off[0]), float(uv_off[1])),
        uv_scale=(float(uv_scale[0]), float(uv_scale[1])),
        specular=(float(spec[0]), float(spec[1]), float(spec[2])),
        gloss=float(spec[3]),
        alpha=float(alpha),
        vertex_color=bool(mflags & OSK_MAT_VERTEX_COLOR),
        two_sided=bool(mflags & OSK_MAT_TWO_SIDED),
        specular_enabled=bool(mflags & OSK_MAT_SPECULAR),
    )

    if vformat == 2:  # OSK_VF_STATIC_NM, stride 24
        vdt = np.dtype([
            ("pos", "<i2", 4), ("nrm", "i1", 4), ("uv", "<f2", 2),
            ("col", "u1", 4), ("tan", "i1", 4),
        ])
    elif vformat == 1:  # OSK_VF_STATIC, stride 20
        vdt = np.dtype([
            ("pos", "<i2", 4), ("nrm", "i1", 4), ("uv", "<f2", 2), ("col", "u1", 4),
        ])
    else:
        raise ValueError(f"{source}: unsupported OSKM vertex format {vformat}")
    if stride != vdt.itemsize:
        raise ValueError(f"{source}: unexpected OSKM stride {stride}")
    v = np.frombuffer(p, dtype=vdt, count=vcount, offset=vert_off)
    positions = v["pos"][:, :3].astype(np.float64) * scale + bias
    normals = v["nrm"][:, :3].astype(np.float64) / 127.0
    uvs = v["uv"].astype(np.float64)
    colors = v["col"].astype(np.float64)[:, :3] / 255.0
    if "tan" in v.dtype.names:
        tan = v["tan"][:, :3].astype(np.float64) / 127.0
        tw = np.sign(v["tan"][:, 3].astype(np.float64))
        n = normalize_rows(normals)
        t = tan - n * np.sum(tan * n, axis=1, keepdims=True)
        t = normalize_rows(t)
        b = np.cross(n, t) * tw[:, None]
    else:
        # No tangent stream: build a simple planar frame around the view axis.
        n = normalize_rows(normals)
        t = np.cross(n, np.array([0.0, 0.0, 1.0]))
        bad = np.linalg.norm(t, axis=1) < 1e-6
        t[bad] = np.cross(n[bad], np.array([1.0, 0.0, 0.0]))
        t = normalize_rows(t)
        b = np.cross(n, t)

    # One submesh expected for the logo. If a pack split it, join submeshes of material 0.
    used_parts, tris_all = [], []
    for si in range(scount):
        vf, vc, ifirst, icnt, mat_i, sflags, sx, sy, sz, sr = struct.unpack_from("<IIIIHH4f", p, sm_off + si * 36)
        if mat_i != 0:
            raise ValueError(f"{source}: logo mesh unexpectedly has multiple materials")
        tri = np.frombuffer(p, dtype="<u2", count=icnt, offset=idx_off + ifirst * 2).astype(np.int32)
        tris_all.append(tri.reshape(-1, 3) + vf)  # absolute vertex indices
        used_parts.append(np.arange(vf, vf + vc, dtype=np.int32))
    if not tris_all:
        raise ValueError(f"{source}: OSKM has no submeshes")
    used = np.concatenate(used_parts)
    remap = np.full(vcount, -1, dtype=np.int32)
    remap[used] = np.arange(len(used), dtype=np.int32)
    positions, normals, tangents, bitangents = positions[used], n[used], t[used], b[used]
    uvs, colors = uvs[used], colors[used]
    triangles = remap[np.concatenate(tris_all)]

    return Mesh(positions, normals, tangents, bitangents, uvs, colors, triangles, material, source)


# ---------------------------------------------------------------------------
# Minimal Bethesda BSA v103/v104 reader (same directory rules as tools/oskc/bsa.cpp)
# ---------------------------------------------------------------------------
class BsaArchive:
    def __init__(self, path: Path):
        self.path = path
        self.f = open(path, "rb")
        head = self.f.read(36)
        if len(head) != 36:
            raise ValueError(f"{path}: short BSA header")
        (magic, version, folder_off, flags, folder_count, file_count,
         total_folder_name_len, total_file_name_len, file_flags) = struct.unpack("<4s8I", head)
        if magic != b"BSA\0" or version not in (103, 104):
            raise ValueError(f"{path}: unsupported BSA")
        self.version = version
        self.flags = flags
        self.folder_count = folder_count
        self.file_count = file_count
        self.total_file_name_len = total_file_name_len
        dir_end = (folder_off + folder_count * 16 + total_folder_name_len + folder_count
                   + file_count * 16 + total_file_name_len)
        self.f.seek(0)
        d = self.f.read(dir_end)
        if len(d) != dir_end:
            raise ValueError(f"{path}: truncated BSA directory")
        folders = []
        q = folder_off
        for _ in range(folder_count):
            _, count, off = struct.unpack_from("<QII", d, q)
            q += 16
            folders.append((count, off))
        default_compressed = bool(flags & 0x4)
        records: List[Tuple[int, int, bool]] = []
        folder_of: List[str] = []
        for count, off in folders:
            q = off - total_file_name_len
            fname = ""
            if flags & 0x1:
                ln = d[q]
                q += 1
                fname = d[q:q + ln].decode("cp1252", "replace").split("\x00", 1)[0]
                q += ln
            for _ in range(count):
                _, sz, data_off = struct.unpack_from("<QII", d, q)
                q += 16
                compressed = default_compressed != bool(sz & 0x40000000)
                records.append((data_off, sz & 0x3FFFFFFF, compressed))
                folder_of.append(fname)
        if len(records) != file_count:
            raise ValueError(f"{path}: BSA file count mismatch")
        names: List[str] = []
        if flags & 0x2:
            q = dir_end - total_file_name_len
            for _ in range(file_count):
                e = d.find(b"\0", q)
                if e < 0:
                    raise ValueError(f"{path}: bad BSA name table")
                names.append(d[q:e].decode("cp1252", "replace"))
                q = e + 1
        else:
            names = [""] * file_count
        self.index: Dict[str, Tuple[int, int, bool]] = {}
        for i in range(file_count):
            folder = folder_of[i].replace("\\", "/").strip("/")
            name = names[i]
            full = (folder + "/" + name) if folder else name
            full = full.replace("\\", "/").lower()
            self.index[full] = records[i]

    def read(self, path: str) -> bytes:
        key = path.replace("\\", "/").lower().lstrip("/")
        data_off, size, compressed = self.index[key]
        self.f.seek(data_off)
        raw = self.f.read(size)
        if len(raw) != size:
            raise ValueError(f"{self.path}: truncated data for {key}")
        p = 0
        # Some v104 archives prefix each record with its embedded path; only skip
        # it when it really names this file (matching tools/oskc/bsa.cpp).
        if self.version == 104 and (self.flags & 0x100) and raw:
            n = raw[0]
            if 1 + n <= len(raw):
                emb = raw[1:1 + n].split(b"\0", 1)[0].replace(b"\\", b"/").decode("latin1").lower()
                if emb.endswith(key.rsplit("/", 1)[-1]):
                    p = 1 + n
        if not compressed:
            return raw[p:]
        if p + 4 > len(raw):
            raise ValueError(f"{self.path}: short compressed record for {key}")
        orig = struct.unpack_from("<I", raw, p)[0]
        out = zlib.decompress(raw[p + 4:])
        if len(out) != orig:
            raise ValueError(f"{self.path}: bad uncompressed size for {key}")
        return out

    def close(self) -> None:
        self.f.close()


def find_ci(directory: Path, name: str) -> Optional[Path]:
    direct = directory / name
    if direct.is_file():
        return direct
    if not directory.is_dir():
        return None
    low = name.lower()
    for p in directory.iterdir():
        if p.name.lower() == low and p.is_file():
            return p
    return None


class SkyrimData:
    """Read-only access to the LE Data directory and its BSA archives."""

    def __init__(self, data_dir: Path):
        self.data_dir = data_dir
        self.archives: Dict[str, BsaArchive] = {}
        if not data_dir.is_dir():
            raise FileNotFoundError(f"Skyrim LE Data directory not found: {data_dir}")
        self.try_add_archive(["Skyrim - Meshes.bsa", "Update.bsa"])
        self.try_add_archive(["Skyrim - Textures.bsa", "Update.bsa"])
        self.try_add_archive(["Skyrim - Interface.bsa"])

    def try_add_archive(self, names: Sequence[str]) -> None:
        for name in names:
            p = find_ci(self.data_dir, name)
            if p is None:
                continue
            key = p.name.lower()
            if key in self.archives:
                continue
            try:
                self.archives[key] = BsaArchive(p)
            except Exception as e:  # noqa: BLE001 - report unreadable archive clearly
                log(f"  BSA unavailable: {p} ({e})")

    def archive_for(self, path: str) -> Optional[BsaArchive]:
        low = path.lower()
        # Override order: Update.bsa (or Update) wins over the main archive.
        for key in ("update.bsa", "skyrim - update.bsa", "skyrim - interface.bsa",
                    "skyrim - textures.bsa", "skyrim - meshes.bsa"):
            arc = self.archives.get(key)
            if arc is not None and low in arc.index:
                return arc
        for arc in self.archives.values():
            if low in arc.index:
                return arc
        return None

    def read(self, path: str) -> bytes:
        arc = self.archive_for(path)
        if arc is not None:
            return arc.read(path)
        loose = self.data_dir.joinpath(*path.split("/"))
        if loose.is_file():
            return loose.read_bytes()
        raise FileNotFoundError(f"{path}: not found in Skyrim BSAs or loose files under {self.data_dir}")


# ---------------------------------------------------------------------------
# NIF reader for logo.nif (Gamebryo 20.2.0.7 / BSVER 83)
# ---------------------------------------------------------------------------
class Reader:
    __slots__ = ("d", "p")

    def __init__(self, data: bytes, pos: int = 0):
        self.d = data
        self.p = pos

    def u8(self) -> int:
        v = self.d[self.p]
        self.p += 1
        return v

    def u16(self) -> int:
        v = struct.unpack_from("<H", self.d, self.p)[0]
        self.p += 2
        return v

    def u32(self) -> int:
        v = struct.unpack_from("<I", self.d, self.p)[0]
        self.p += 4
        return v

    def i32(self) -> int:
        v = struct.unpack_from("<i", self.d, self.p)[0]
        self.p += 4
        return v

    def f32(self) -> float:
        v = struct.unpack_from("<f", self.d, self.p)[0]
        self.p += 4
        return v

    def take(self, n: int) -> bytes:
        v = self.d[self.p:self.p + n]
        self.p += n
        return v

    def f32s(self, n: int) -> np.ndarray:
        v = np.frombuffer(self.d, dtype="<f4", count=n, offset=self.p).astype(np.float64)
        self.p += n * 4
        return v

    def u16s(self, n: int) -> np.ndarray:
        v = np.frombuffer(self.d, dtype="<u2", count=n, offset=self.p).astype(np.int32)
        self.p += n * 2
        return v


class Nif:
    def __init__(self, data: bytes, label: str):
        self.d = data
        self.label = label
        r = Reader(data)
        line_end = data.find(b"\n")
        if line_end < 0 or not data[:line_end].startswith(b"Gamebryo File Format"):
            raise ValueError(f"{label}: not a Gamebryo NIF")
        r.p = line_end + 1
        self.version = r.u32()
        if self.version != 0x14020007:
            raise ValueError(f"{label}: unsupported NIF version {self.version:#x}")
        if r.u8() != 1:
            raise ValueError(f"{label}: big-endian NIF not supported")
        self.user_version = r.u32()
        self.nblocks = r.u32()
        self.bs_version = r.u32() if self.user_version >= 10 else 0
        if self.user_version >= 10:
            for _ in range(3):
                r.take(r.u8())
        ntypes = r.u16()
        self.types = [r.take(r.u32()).decode("ascii", "replace") for _ in range(ntypes)]
        self.type_of = [r.u16() & 0x7FFF for _ in range(self.nblocks)]
        self.sizes = [r.u32() for _ in range(self.nblocks)]
        nstr = r.u32()
        r.u32()  # max length
        self.strings = [r.take(r.u32()).decode("cp1252", "replace") for _ in range(nstr)]
        ngroups = r.u32()
        r.take(4 * ngroups)
        self.offsets = []
        off = r.p
        for sz in self.sizes:
            self.offsets.append(off)
            off += sz
        if off > len(data):
            raise ValueError(f"{label}: block table beyond end of file")

    def type(self, b: int) -> str:
        return self.types[self.type_of[b]]

    def reader(self, b: int) -> Reader:
        return Reader(self.d, self.offsets[b])

    def string(self, idx: int) -> str:
        if 0 <= idx < len(self.strings):
            return self.strings[idx]
        return ""

    def block_of_type(self, name: str) -> Optional[int]:
        for i in range(self.nblocks):
            if self.type(i) == name:
                return i
        return None

    def read_av(self, r: Reader, apply_scale: bool = True):
        """NiAVObject common prefix. Returns (name, flags, local 4x4)."""
        name = self.string(r.u32())
        nextra = r.u32()
        r.take(4 * nextra)
        controller = r.i32()
        flags = r.u32() if self.bs_version > 26 else r.u16()
        t = r.f32s(3)
        rot = r.f32s(9)
        scale = r.f32()
        if self.bs_version <= 34:
            r.take(4 * r.u32())
        collision = r.i32()
        local = np.eye(4, dtype=np.float64)
        local[:3, :3] = rot.reshape(3, 3) * (scale if apply_scale else 1.0)
        local[:3, 3] = t
        return name, flags, controller, collision, local

    def read_net(self, r: Reader) -> None:
        r.u32()  # name string index
        nextra = r.u32()
        r.take(4 * nextra)
        r.i32()  # controller

    def read_texture_set(self, b: int) -> List[str]:
        r = self.reader(b)
        n = r.u32()
        out: List[str] = []
        for _ in range(n):
            s = r.take(r.u32()).decode("cp1252", "replace")
            out.append(s.replace("\\", "/").lower().lstrip("/"))
        return out

    def read_shader(self, b: int, has_vertex_color: bool) -> Tuple[Material, str]:
        r = self.reader(b)
        shader_type = r.u32()
        self.read_net(r)
        flags1 = r.u32()
        flags2 = r.u32()
        uv_offset = (r.f32(), r.f32())
        uv_scale = (r.f32(), r.f32())
        tex_set = r.i32()
        emissive = (r.f32(), r.f32(), r.f32())
        emissive_mult = r.f32()
        clamp_mode = r.u32()
        alpha = r.f32()
        refraction = r.f32()
        gloss = r.f32()
        spec_raw = (r.f32(), r.f32(), r.f32())
        spec_strength = r.f32()
        lighting_effect = (r.f32(), r.f32())
        # Type-specific trailing fields (BSVER 83 / nif.xml)
        if shader_type == 1:
            r.f32()
        elif shader_type in (5, 6):
            r.take(12)
        elif shader_type == 7:
            r.take(8)
        elif shader_type == 11:
            r.take(20)
        elif shader_type == 14:
            r.take(16)
        elif shader_type == 16:
            r.take(16)
        if self.type(b) != "BSLightingShaderProperty":
            raise ValueError(f"{self.label}: unexpected shader block {self.type(b)}")
        textures = self.read_texture_set(tex_set) if tex_set >= 0 else []
        diffuse = textures[0] if len(textures) > 0 else ""
        normal = textures[1] if len(textures) > 1 and textures[1] else None
        if not diffuse:
            raise ValueError(f"{self.label}: logo shader has no diffuse texture")
        specular = tuple(float(c * spec_strength) for c in spec_raw)
        mat = Material(
            diffuse_path=diffuse,
            normal_path=normal,
            uv_offset=(float(uv_offset[0]), float(uv_offset[1])),
            uv_scale=(float(uv_scale[0]), float(uv_scale[1])),
            specular=(float(specular[0]), float(specular[1]), float(specular[2])),
            gloss=float(gloss),
            alpha=float(alpha),
            vertex_color=bool(flags2 & 0x20) and has_vertex_color,
            two_sided=bool(flags2 & 0x10),
            specular_enabled=bool(flags1 & 0x1),
        )
        detail = (f"flags1={flags1:#010x} flags2={flags2:#010x} gloss={gloss:.3f} "
                  f"specColor=({specular[0]:.4f},{specular[1]:.4f},{specular[2]:.4f}) "
                  f"uvScale=({uv_scale[0]:g},{uv_scale[1]:g}) type={shader_type}")
        return mat, detail

    def read_tri_shape_data(self, b: int):
        r = self.reader(b)
        r.i32()  # group id
        nv = r.u16()
        r.u8()   # keep flags
        r.u8()   # compress flags
        has_pos = r.u8()
        if not has_pos:
            raise ValueError(f"{self.label}: packed NIF positions are not supported")
        pos = r.f32s(nv * 3).reshape(nv, 3)
        vflags = r.u16()
        r.u32()  # material CRC
        has_n = r.u8()
        nrm = bitan_raw = tan_raw = None
        if has_n:
            nrm = r.f32s(nv * 3).reshape(nv, 3)
            if vflags & 0x1000:
                # nif.xml order: "Tangents", then "Bitangents". The converter's
                # validated mapping is Tangents=dP/dv, Bitangents=dP/du.
                tan_raw = r.f32s(nv * 3).reshape(nv, 3)
                bitan_raw = r.f32s(nv * 3).reshape(nv, 3)
        bound = r.f32s(4)
        has_col = r.u8()
        col = r.f32s(nv * 4).reshape(nv, 4) if has_col else None
        nuv_sets = vflags & 1 if self.bs_version > 0 else (vflags & 0x3F)
        if nuv_sets < 1:
            raise ValueError(f"{self.label}: geometry has no UV set")
        uv = r.f32s(nv * 2).reshape(nv, 2)
        if nuv_sets > 1:
            r.take((nuv_sets - 1) * nv * 8)
        r.u16()  # consistency flags
        r.i32()  # additional data
        ntri = r.u16()
        r.u32()  # triangle points
        has_tris = r.u8()
        if not has_tris:
            raise ValueError(f"{self.label}: geometry has no triangle list")
        tris = r.u16s(ntri * 3).reshape(ntri, 3)
        return dict(nv=nv, pos=pos, nrm=nrm, tan_raw=tan_raw, bitan_raw=bitan_raw,
                    col=col, uv=uv, tris=tris, vflags=vflags)

    def read_logo(self) -> Tuple[Mesh, str]:
        # Root transform (BSFadeNode "Logo") is part of the placement chain.
        parent = np.eye(4, dtype=np.float64)
        if self.nblocks and self.type(0) in ("BSFadeNode", "NiNode"):
            r0 = self.reader(0)
            _, _, _, _, parent = self.read_av(r0)

        shapes = [i for i in range(self.nblocks) if self.type(i) == "NiTriShape"]
        if len(shapes) != 1:
            raise ValueError(f"{self.label}: expected one NiTriShape, found {len(shapes)}")
        b = shapes[0]
        r = self.reader(b)
        name, flags, controller, collision, local = self.read_av(r)
        data_b = r.i32()
        skin_b = r.i32()
        nmat = r.u32()
        r.take(8 * nmat)
        r.i32()  # active material
        r.u8()   # needs update
        shader_b = r.i32()
        alpha_b = r.i32()
        if data_b < 0 or self.type(data_b) != "NiTriShapeData":
            raise ValueError(f"{self.label}: unsupported geometry data block")
        if shader_b < 0 or self.type(shader_b) != "BSLightingShaderProperty":
            raise ValueError(f"{self.label}: missing BSLightingShaderProperty")
        gd = self.read_tri_shape_data(data_b)
        material, mat_detail = self.read_shader(shader_b, gd["col"] is not None)

        nv = gd["nv"]
        pos = gd["pos"]
        nrm = gd["nrm"] if gd["nrm"] is not None else np.tile([0.0, 1.0, 0.0], (nv, 1))
        uv = gd["uv"]
        col = gd["col"][:, :3] if gd["col"] is not None else np.ones((nv, 3))
        tris = gd["tris"]
        if gd["tan_raw"] is None or gd["bitan_raw"] is None:
            raise ValueError(f"{self.label}: logo geometry has no source tangent space")

        # Geometry data -> shape local -> root parent.
        world = parent @ local
        m3 = world[:3, :3]
        pos_w = pos @ m3.T + world[:3, 3]
        nmat = np.linalg.inv(m3).T
        nrm_w = nrm @ nmat.T
        t_w = gd["bitan_raw"] @ m3.T   # NIF "Bitangents" = dP/du
        b_w = gd["tan_raw"] @ m3.T     # NIF "Tangents"   = dP/dv
        n, t, bt = orthonormal_frame(nrm_w, t_w, b_w)

        source = (f"{self.label}: NiTriShape '{name}' {nv} vertices {len(tris)} triangles, "
                  f"{mat_detail}")
        mesh = Mesh(pos_w, n, t, bt, uv, col.astype(np.float64), tris.astype(np.int32),
                    material, source)
        return mesh, mat_detail


def load_mesh_from_nif(data: bytes, label: str) -> Mesh:
    nif = Nif(data, label)
    mesh, _ = nif.read_logo()
    return mesh


# ---------------------------------------------------------------------------
# DDS decoder (BC1/DXT1, BC2/DXT3, BC3/DXT5 and simple uncompressed masks)
# ---------------------------------------------------------------------------
def _bc_color_palette(c0: np.ndarray, c1: np.ndarray, four_color: bool):
    """Return (palette RGB [bh,bw,4,3] float, alpha codes [bh,bw,4])."""
    def rgb565(c):
        r = ((c >> 11) & 31).astype(np.float64)
        g = ((c >> 5) & 63).astype(np.float64)
        b = (c & 31).astype(np.float64)
        r = (r * 255.0 + 15.5) / 31.0
        g = (g * 255.0 + 31.5) / 63.0
        b = (b * 255.0 + 15.5) / 31.0
        return r, g, b

    r0, g0, b0 = rgb565(c0)
    r1, g1, b1 = rgb565(c1)
    pal = np.empty(c0.shape + (4, 3), dtype=np.float32)
    pal[..., 0, 0], pal[..., 0, 1], pal[..., 0, 2] = r0, g0, b0
    pal[..., 1, 0], pal[..., 1, 1], pal[..., 1, 2] = r1, g1, b1
    if four_color:
        # DXT3 / DXT5 colour blocks always use the 4-colour interpolation.
        pal[..., 2, 0] = (2.0 * r0 + r1) / 3.0
        pal[..., 2, 1] = (2.0 * g0 + g1) / 3.0
        pal[..., 2, 2] = (2.0 * b0 + b1) / 3.0
        pal[..., 3, 0] = (r0 + 2.0 * r1) / 3.0
        pal[..., 3, 1] = (g0 + 2.0 * g1) / 3.0
        pal[..., 3, 2] = (b0 + 2.0 * b1) / 3.0
        return pal, None

    # BC1: the 3- vs 4-colour mode is chosen per 4x4 block.
    gt = (c0 > c1)
    r2 = np.where(gt, (2.0 * r0 + r1) / 3.0, (r0 + r1) / 2.0)
    g2 = np.where(gt, (2.0 * g0 + g1) / 3.0, (g0 + g1) / 2.0)
    b2 = np.where(gt, (2.0 * b0 + b1) / 3.0, (b0 + b1) / 2.0)
    r3 = np.where(gt, (r0 + 2.0 * r1) / 3.0, 0.0)
    g3 = np.where(gt, (g0 + 2.0 * g1) / 3.0, 0.0)
    b3 = np.where(gt, (b0 + 2.0 * b1) / 3.0, 0.0)
    pal[..., 2, 0], pal[..., 2, 1], pal[..., 2, 2] = r2, g2, b2
    pal[..., 3, 0], pal[..., 3, 1], pal[..., 3, 2] = r3, g3, b3
    alpha = np.empty(c0.shape + (4,), dtype=np.float32)
    alpha[..., 0] = 255.0
    alpha[..., 1] = 255.0
    alpha[..., 2] = 255.0
    alpha[..., 3] = np.where(gt, 255.0, 0.0)
    return pal, alpha


def _decode_dxt(data: bytes, offset: int, w: int, h: int, kind: str) -> np.ndarray:
    bw, bh = (w + 3) // 4, (h + 3) // 4
    if kind == "DXT1":
        bsize = 8
    else:
        bsize = 16
    need = bw * bh * bsize
    arr = np.frombuffer(data, dtype=np.uint8, count=need, offset=offset).reshape(bh, bw, bsize)
    if kind == "DXT1":
        cblock = arr
        color_off = 0
    elif kind == "DXT3":
        cblock = arr[..., 8:16]
        color_off = 8
    else:
        cblock = arr[..., 8:16]
        color_off = 8
    c0 = cblock[..., 0].astype(np.uint16) | (cblock[..., 1].astype(np.uint16) << 8)
    c1 = cblock[..., 2].astype(np.uint16) | (cblock[..., 3].astype(np.uint16) << 8)
    pal, bc1_alpha = _bc_color_palette(c0, c1, four_color=(kind != "DXT1"))
    bits = (cblock[..., 4].astype(np.uint32) | (cblock[..., 5].astype(np.uint32) << 8) |
            (cblock[..., 6].astype(np.uint32) << 16) | (cblock[..., 7].astype(np.uint32) << 24))
    shifts = (2 * np.arange(16)).astype(np.uint32)
    ci = ((bits[..., None] >> shifts) & 3).astype(np.intp)  # (bh, bw, 16)

    if kind == "DXT1":
        alpha_blocks = bc1_alpha  # (bh,bw,4) indexed by ci
    elif kind == "DXT3":
        araw = arr[..., :8].copy()  # explicit 4-bit alpha, 16 nibbles little-endian
        abits = araw.view("<u8").reshape(bh, bw)
        ash = (4 * np.arange(16)).astype(np.uint64)
        ai = ((abits[..., None] >> ash) & 0xF).astype(np.float64)
        alpha_blocks = ai * 17.0  # direct per-pixel alpha
    else:  # DXT5
        a0 = arr[..., 0].astype(np.float64)
        a1 = arr[..., 1].astype(np.float64)
        ab = (arr[..., 2].astype(np.uint64) | (arr[..., 3].astype(np.uint64) << 8) |
              (arr[..., 4].astype(np.uint64) << 16) | (arr[..., 5].astype(np.uint64) << 24) |
              (arr[..., 6].astype(np.uint64) << 32) | (arr[..., 7].astype(np.uint64) << 40))
        ash = (3 * np.arange(16)).astype(np.uint64)
        ai = ((ab[..., None] >> ash) & 7).astype(np.intp)
        # 8-alpha palette (a0 > a1) and 6-alpha + 0/255 palette (a0 <= a1)
        p8 = np.empty((bh, bw, 8), dtype=np.float64)
        p8[..., 0] = a0
        p8[..., 1] = a1
        for k in range(2, 8):
            p8[..., k] = ((8 - k) * a0 + (k - 1) * a1) / 7.0
        p6 = np.empty((bh, bw, 8), dtype=np.float64)
        p6[..., 0] = a0
        p6[..., 1] = a1
        for k in range(2, 6):
            p6[..., k] = ((6 - k) * a0 + (k - 1) * a1) / 5.0
        p6[..., 6] = 0.0
        p6[..., 7] = 255.0
        use8 = (a0 > a1)[..., None]
        apal = np.where(use8, p8, p6)
        br = np.arange(bh)[:, None]
        bc = np.arange(bw)[None, :]
        alpha_blocks = apal[br[:, :, None], bc[:, :, None], ai]  # (bh,bw,16)

    br = np.arange(bh)[:, None]
    bc = np.arange(bw)[None, :]
    rgb = pal[br[:, :, None], bc[:, :, None], ci]  # (bh,bw,16,3)
    if kind == "DXT1":
        a = bc1_alpha[br[:, :, None], bc[:, :, None], ci]
    else:
        a = alpha_blocks
    rgb = np.clip(np.rint(rgb), 0, 255).astype(np.uint8)
    a = np.clip(np.rint(a), 0, 255).astype(np.uint8)
    # (bh,bw,16) -> (bh*4, bw*4) with 4x4 block pixel order k = y*4+x.
    rgb = rgb.reshape(bh, bw, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(bh * 4, bw * 4, 3)
    a = a.reshape(bh, bw, 4, 4).transpose(0, 2, 1, 3).reshape(bh * 4, bw * 4)
    out = np.empty((bh * 4, bw * 4, 4), dtype=np.uint8)
    out[..., :3] = rgb
    out[..., 3] = a
    return out[:h, :w].copy()


def decode_dds(data: bytes, label: str = "DDS") -> np.ndarray:
    """Decode the first mip of a DDS file into an (H,W,4) uint8 RGBA array."""
    if len(data) < 128 or data[:4] != b"DDS ":
        raise ValueError(f"{label}: not a DDS file")
    size, flags, h, w, pitch, depth, mips = struct.unpack_from("<7I", data, 4)
    if size != 124 or not w or not h:
        raise ValueError(f"{label}: bad DDS header")
    pf_size, pf_flags, fourcc, bits, rm, gm, bm, am = struct.unpack_from("<II4sIIIII", data, 76)
    offset = 128
    if pf_flags & 0x4:  # DDPF_FOURCC
        cc = fourcc.decode("ascii", "replace")
        if cc in ("DXT1", "DXT3", "DXT5"):
            return _decode_dxt(data, offset, w, h, cc)
        if cc in ("ATI1", "BC4U", "ATI2", "BC5U", "DX10"):
            raise ValueError(f"{label}: unsupported DDS format {cc}")
        raise ValueError(f"{label}: unsupported DDS FourCC {cc!r}")
    if pf_flags & (0x40 | 0x20000 | 0x2):  # RGB / LUMINANCE / ALPHA
        if bits not in (8, 16, 24, 32):
            raise ValueError(f"{label}: unsupported uncompressed bit depth {bits}")
        bpp = bits // 8
        raw = np.frombuffer(data, dtype=np.uint8, count=w * h * bpp, offset=offset).reshape(h, w, bpp)
        if bits == 8:
            px = raw[..., 0].astype(np.uint32)
            out = np.zeros((h, w, 4), dtype=np.uint8)
            out[..., :3] = px[..., None]
            out[..., 3] = 255
            return out
        px = np.zeros((h, w), dtype=np.uint32)
        for i in range(bpp):
            px |= raw[..., i].astype(np.uint32) << (8 * i)

        def chan(mask: int) -> np.ndarray:
            if not mask:
                return np.full((h, w), 255, dtype=np.uint8)
            sh = (mask & -mask).bit_length() - 1
            nb = bin(mask).count("1")
            v = (px & mask) >> sh
            if nb >= 8:
                return (v >> (nb - 8)).astype(np.uint8)
            return ((v * 255 + ((1 << nb) - 1) // 2) // ((1 << nb) - 1)).astype(np.uint8)

        out = np.empty((h, w, 4), dtype=np.uint8)
        # DDS masks are RGB order in the header; data words are little-endian.
        if pf_flags & 0x20000:  # luminance
            lum = chan(rm)
            out[..., :3] = lum[..., None]
        else:
            out[..., 0] = chan(rm)
            out[..., 1] = chan(gm)
            out[..., 2] = chan(bm)
        out[..., 3] = chan(am) if (pf_flags & 0x1) and am else 255
        return out
    raise ValueError(f"{label}: unsupported DDS pixel format flags {pf_flags:#x}")


# ---------------------------------------------------------------------------
# Renderer
# ---------------------------------------------------------------------------
def srgb_to_linear(c: np.ndarray) -> np.ndarray:
    c = c.astype(np.float32)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4).astype(np.float32)


def linear_to_srgb(c: np.ndarray) -> np.ndarray:
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def aces_filmic(x: np.ndarray) -> np.ndarray:
    x = np.clip(x, 0.0, None)
    return np.clip((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0)


def bilinear_wrap(tex: np.ndarray, u: np.ndarray, v: np.ndarray) -> np.ndarray:
    """Bilinear texture sample; u,v wrap (the logo material uses wrap mode)."""
    h, w = tex.shape[:2]
    x = (u % 1.0) * w - 0.5
    y = (v % 1.0) * h - 0.5
    x0 = np.floor(x).astype(np.int64)
    y0 = np.floor(y).astype(np.int64)
    fx = (x - x0).astype(np.float32)[:, None]
    fy = (y - y0).astype(np.float32)[:, None]
    x0m, x1m = x0 % w, (x0 + 1) % w
    y0m, y1m = y0 % h, (y0 + 1) % h
    top = tex[y0m, x0m] * (1.0 - fx) + tex[y0m, x1m] * fx
    bot = tex[y1m, x0m] * (1.0 - fx) + tex[y1m, x1m] * fx
    return (top * (1.0 - fy) + bot * fy).astype(np.float32)


# Studio light rig (object space: +X is object right = screen left, +Y is
# towards the camera, +Z is up). Direction points from the surface to the light.
LIGHTS = (
    # direction, intensity, diffuse weight, specular weight
    ((0.45, 0.62, 0.66), 3.40, 0.34, 0.90),   # key: upper-left, front
    ((-0.65, 0.50, 0.05), 1.20, 0.25, 0.55),  # fill: right, front
    ((0.10, 0.30, -0.90), 0.90, 0.18, 0.42),  # rim: low fill for bevels
)
AMBIENT_BOTTOM = 0.20
AMBIENT_TOP = 0.38
EXPOSURE = 0.70


def render_mesh(mesh: Mesh, diffuse_tex: np.ndarray, normal_tex: Optional[np.ndarray],
                height: int = 1024, ssaa: int = 3) -> Image.Image:
    mat = mesh.material
    pos = mesh.positions.astype(np.float64)
    normals = mesh.normals.astype(np.float64)
    tangents = mesh.tangents.astype(np.float64)
    bitangents = mesh.bitangents.astype(np.float64)
    colors = mesh.colors.astype(np.float64)
    tris = mesh.triangles
    uvs = mesh.uvs.astype(np.float64)

    # Official front view: camera at +Y looking along -Y, up = +Z, so screen
    # right = object -X and depth = object +Y. This is the orientation of the
    # Skyrim emblem (dragon head on the right).
    sx = -pos[:, 0]
    sy = pos[:, 2]
    depth = pos[:, 1]
    x0, x1 = float(sx.min()), float(sx.max())
    y0, y1 = float(sy.min()), float(sy.max())
    if x1 <= x0 or y1 <= y0:
        raise ValueError("degenerate projected bounds")
    W = int(math.ceil((x1 - x0) / (y1 - y0) * height))
    Hs, Ws = height * ssaa, W * ssaa

    # Material UV transform.
    u_all = uvs[:, 0] * mat.uv_scale[0] + mat.uv_offset[0]
    v_all = uvs[:, 1] * mat.uv_scale[1] + mat.uv_offset[1]

    # Front-facing test for the +Y camera. The NIF material is single-sided
    # (flags2 Double_Sided clear), so the back shell is culled like in Skyrim.
    fn = np.cross(pos[tris[:, 1]] - pos[tris[:, 0]], pos[tris[:, 2]] - pos[tris[:, 0]])
    facing = (fn[:, 1] > 0.0) if not mat.two_sided else np.ones(len(tris), dtype=bool)
    if not facing.any():
        raise ValueError("no front-facing triangles")
    light_list = []
    for direction, intensity, diff_w, spec_w in LIGHTS:
        L = np.array(direction, dtype=np.float64)
        L /= np.linalg.norm(L)
        light_list.append((L, intensity, diff_w, spec_w, L + np.array([0.0, 1.0, 0.0])))
    light_list = [(L, inten, dw, sw, Hh / np.linalg.norm(Hh)) for L, inten, dw, sw, Hh in light_list]
    spec_color = np.array(mat.specular, dtype=np.float32)
    gloss = float(mat.gloss)
    use_normal = (normal_tex is not None) and (not mat.normal_path is None)
    use_vcol = bool(mat.vertex_color)
    use_spec = bool(mat.specular_enabled) and gloss > 0.0
    Vdir = np.array([0.0, 1.0, 0.0], dtype=np.float64)

    color = np.zeros((Hs, Ws, 3), dtype=np.float32)
    mask = np.zeros((Hs, Ws), dtype=bool)
    zbuf = np.full((Hs, Ws), -1e30, dtype=np.float32)
    order = np.nonzero(facing)[0]
    # Draw in stable order; the z-buffer resolves overlaps.
    for ti in order:
        i0, i1, i2 = (int(tris[ti, 0]), int(tris[ti, 1]), int(tris[ti, 2]))
        px = (sx[[i0, i1, i2]] - x0) / (x1 - x0) * Ws
        py = (1.0 - (sy[[i0, i1, i2]] - y0) / (y1 - y0)) * Hs
        minx = max(0, int(math.floor(px.min())))
        maxx = min(Ws - 1, int(math.ceil(px.max())))
        miny = max(0, int(math.floor(py.min())))
        maxy = min(Hs - 1, int(math.ceil(py.max())))
        if maxx < minx or maxy < miny:
            continue
        den = (py[1] - py[2]) * (px[0] - px[2]) + (px[2] - px[1]) * (py[0] - py[2])
        if abs(den) < 1e-12:
            continue
        X, Y = np.meshgrid(np.arange(minx, maxx + 1) + 0.5, np.arange(miny, maxy + 1) + 0.5)
        w0 = ((py[1] - py[2]) * (X - px[2]) + (px[2] - px[1]) * (Y - py[2])) / den
        w1 = ((py[2] - py[0]) * (X - px[2]) + (px[0] - px[2]) * (Y - py[2])) / den
        w2 = 1.0 - w0 - w1
        inside = (w0 >= -1e-7) & (w1 >= -1e-7) & (w2 >= -1e-7)
        if not inside.any():
            continue
        z = (w0 * depth[i0] + w1 * depth[i1] + w2 * depth[i2]).astype(np.float32)
        sub_z = zbuf[miny:maxy + 1, minx:maxx + 1]
        ok = inside & (z > sub_z + 1e-9)
        if not ok.any():
            continue
        a0 = w0[ok]
        a1 = w1[ok]
        a2 = w2[ok]
        u = (a0 * u_all[i0] + a1 * u_all[i1] + a2 * u_all[i2]).astype(np.float64)
        v = (a0 * v_all[i0] + a1 * v_all[i1] + a2 * v_all[i2]).astype(np.float64)
        # Interpolated frame
        n = a0[:, None] * normals[i0] + a1[:, None] * normals[i1] + a2[:, None] * normals[i2]
        t = a0[:, None] * tangents[i0] + a1[:, None] * tangents[i1] + a2[:, None] * tangents[i2]
        b = a0[:, None] * bitangents[i0] + a1[:, None] * bitangents[i1] + a2[:, None] * bitangents[i2]
        n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        t = t - n * np.sum(t * n, axis=1, keepdims=True)
        t = t / np.maximum(np.linalg.norm(t, axis=1, keepdims=True), 1e-12)
        b = b - n * np.sum(b * n, axis=1, keepdims=True)
        b = b - t * np.sum(b * t, axis=1, keepdims=True)
        b = b / np.maximum(np.linalg.norm(b, axis=1, keepdims=True), 1e-12)
        if mat.two_sided and fn[ti, 1] < 0.0:
            # Not used by logo.nif; kept so another pack variant stays correct.
            n = -n
            b = -b
        if use_normal:
            nm = bilinear_wrap(normal_tex, u, v)
            nl = np.linalg.norm(nm, axis=1, keepdims=True)
            nm = nm / np.maximum(nl, 1e-12)
            nw = t * nm[:, 0:1] + b * nm[:, 1:2] + n * nm[:, 2:3]
            nw = nw / np.maximum(np.linalg.norm(nw, axis=1, keepdims=True), 1e-12)
        else:
            nw = n
        albedo = bilinear_wrap(diffuse_tex, u, v)
        if use_vcol:
            c = a0[:, None] * colors[i0] + a1[:, None] * colors[i1] + a2[:, None] * colors[i2]
            albedo = albedo * c.astype(np.float32)
        hemi = (0.5 + 0.5 * nw[:, 2]).astype(np.float32)
        out = albedo * (AMBIENT_BOTTOM * (1.0 - hemi) + AMBIENT_TOP * hemi)[:, None]
        for L, inten, dw, sw, Hh in light_list:
            ndl = np.clip(nw @ L, 0.0, 1.0).astype(np.float32)
            out = out + albedo * (ndl * (inten * dw))[:, None]
            if use_spec:
                ndh = np.clip(nw @ Hh, 0.0, 1.0).astype(np.float32)
                spec = np.power(ndh, gloss) * np.float32(inten * sw)
                out = out + spec[:, None] * spec_color[None, :]
        # Store linear HDR shading for covered subsamples.
        reg = color[miny:maxy + 1, minx:maxx + 1]
        reg[ok] = out
        sub_z[ok] = z[ok]
        m = mask[miny:maxy + 1, minx:maxx + 1]
        m[ok] = True

    # Box-filter supersamples: premultiplied colour and coverage.
    prem = color.reshape(height, ssaa, W, ssaa, 3).sum(axis=(1, 3), dtype=np.float32)
    cov = mask.reshape(height, ssaa, W, ssaa).mean(axis=(1, 3), dtype=np.float32)
    rgb_lin = prem / np.maximum(cov[..., None], 1e-6)
    alpha = np.clip(cov * mat.alpha, 0.0, 1.0).astype(np.float32)
    rgb = linear_to_srgb(aces_filmic(rgb_lin * EXPOSURE)).astype(np.float32)
    rgba = np.empty((height, W, 4), dtype=np.uint8)
    rgba[..., :3] = np.clip(np.rint(rgb * 255.0), 0, 255).astype(np.uint8)
    rgba[..., 3] = np.clip(np.rint(cov * 255.0), 0, 255).astype(np.uint8)
    # Zero RGB in fully transparent pixels, then tightly crop to non-zero alpha.
    rgba[rgba[..., 3] == 0] = 0
    ys, xs = np.nonzero(rgba[..., 3] > 0)
    if len(xs) == 0:
        raise ValueError("render produced an empty image")
    crop = rgba[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    return Image.fromarray(crop, mode="RGBA")


# ---------------------------------------------------------------------------
# Source assembly
# ---------------------------------------------------------------------------
def default_azahar_pack() -> Path:
    appdata = os.environ.get("APPDATA")
    base = Path(appdata) if appdata else Path.home() / ".local" / "share"
    return base / "Azahar" / "sdmc" / "3ds" / "OpenSK58" / "menu_meshes.osk"


def load_logo_mesh(data: SkyrimData, pack_path: Optional[Path]) -> Mesh:
    # 1) Use the live Azahar menu_meshes.osk if it carries the logo mesh.
    if pack_path is not None and pack_path.is_file():
        pack = read_osk_pack(pack_path)
        entry = pack.get(NIF_PATH)
        if entry is not None:
            off, size, kind = entry
            if kind == 1:
                raw = pack_path.read_bytes()
                mesh = mesh_from_oskm(raw, off, size, f"{pack_path} [{NIF_PATH}]")
                log(f"mesh source: {pack_path} entry {NIF_PATH} ({mesh.positions.shape[0]} vertices, "
                    f"{mesh.triangles.shape[0]} triangles)")
                return mesh
            log(f"pack {pack_path}: {NIF_PATH} is not an OSKM mesh entry (kind {kind}); using BSA NIF")
        else:
            log(f"pack {pack_path}: {len(pack)} entries, no {NIF_PATH}; using original NIF from Skyrim - Meshes.bsa")
    elif pack_path is not None:
        log(f"pack {pack_path}: not found; using original NIF from Skyrim - Meshes.bsa")

    # 2) Original NIF from Skyrim - Meshes.bsa (or an override archive).
    raw = data.read(NIF_PATH)
    mesh = load_mesh_from_nif(raw, f"BSA:{NIF_PATH}")
    log(f"mesh source: {NIF_PATH} from BSA/Data ({mesh.positions.shape[0]} vertices, "
        f"{mesh.triangles.shape[0]} triangles)")
    return mesh


def load_texture(data: SkyrimData, rel_path: str, role: str) -> Tuple[np.ndarray, str, Tuple[int, int, str]]:
    raw = data.read(rel_path)
    # Prefer our own decoder so the pipeline does not depend on Pillow's DDS build.
    rgba = decode_dds(raw, rel_path)
    # Optional cross-check against Pillow when it can open the same DDS.
    try:
        ref = np.asarray(Image.open(io.BytesIO(raw)).convert("RGBA"), dtype=np.int16)
        if ref.shape == rgba.shape:
            diff = int(np.max(np.abs(ref.astype(np.int16) - rgba.astype(np.int16))))
            note = f"pillow-max-diff={diff}"
        else:
            note = "pillow-size-mismatch"
    except Exception:  # noqa: BLE001 - Pillow may lack DDS support; ours is authoritative
        note = "pillow-unavailable"
    h, w = rgba.shape[:2]
    header = raw[84:88].decode("ascii", "replace")
    log(f"texture {role}: {rel_path} {w}x{h} {header} ({len(raw)} B, {note})")
    if role == "diffuse":
        tex = srgb_to_linear(rgba[..., :3].astype(np.float32) / 255.0)
    else:
        tex = (rgba[..., :3].astype(np.float32) / 255.0 * 2.0 - 1.0).astype(np.float32)
    return tex, rel_path, (w, h, header)


def main(argv: Optional[Sequence[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--data", type=Path, default=Path(os.environ.get("SKYRIM_DATA", str(DEFAULT_DATA))),
                    help="Skyrim LE Data directory (read only)")
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT, help="output PNG path")
    ap.add_argument("--height", type=int, default=1024, help="target render height before tight crop (default 1024)")
    ap.add_argument("--ssaa", type=int, default=3, help="supersampling factor (default 3)")
    ap.add_argument("--pack", type=Path, default=default_azahar_pack(),
                    help="menu_meshes.osk to check for an OSKM logo entry")
    args = ap.parse_args(argv)

    if args.height < 300:
        ap.error("--height must be at least 300 for the final dragon sigil")
    if args.ssaa < 1 or args.ssaa > 8:
        ap.error("--ssaa must be in 1..8")

    data = SkyrimData(args.data)
    mesh = load_logo_mesh(data, args.pack)
    mat = mesh.material
    log(f"material: diffuse={mat.diffuse_path} normal={mat.normal_path} uvScale={mat.uv_scale} "
        f"specColor=({mat.specular[0]:.4f},{mat.specular[1]:.4f},{mat.specular[2]:.4f}) "
        f"gloss={mat.gloss:g} alpha={mat.alpha:g} vertexColor={mat.vertex_color} twoSided={mat.two_sided}")

    diffuse_tex, _, _ = load_texture(data, mat.diffuse_path, "diffuse")
    normal_tex = None
    if mat.normal_path:
        normal_tex, _, _ = load_texture(data, mat.normal_path, "normal")

    # Validate the mesh before rendering.
    if mesh.triangles.min() < 0 or mesh.triangles.max() >= len(mesh.positions):
        raise ValueError("triangle index out of range")
    log(f"geometry: {len(mesh.positions)} vertices, {len(mesh.triangles)} triangles, "
        f"bounds min={np.round(mesh.positions.min(axis=0), 3).tolist()} "
        f"max={np.round(mesh.positions.max(axis=0), 3).tolist()}")

    img = render_mesh(mesh, diffuse_tex, normal_tex, height=args.height, ssaa=args.ssaa)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    img.save(args.out, format="PNG", optimize=True)

    a = np.asarray(img)
    alpha = a[..., 3]
    ys, xs = np.nonzero(alpha > 0)
    log(f"wrote {args.out}: {img.size[0]}x{img.size[1]} RGBA, "
        f"alpha bbox x {xs.min()}..{xs.max()} y {ys.min()}..{ys.max()}, "
        f"opaque={int((alpha == 255).sum())} partial={int(((alpha > 0) & (alpha < 255)).sum())}, "
        f"{args.out.stat().st_size} bytes")
    if img.size[1] < 300:
        raise SystemExit(f"output height {img.size[1]} is below 300")
    log(f"sha256 {hashlib.sha256(args.out.read_bytes()).hexdigest()}  {args.out.name}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # noqa: BLE001 - clean CLI failure
        print(f"title_dragon93: {exc}", file=sys.stderr)
        sys.exit(1)
