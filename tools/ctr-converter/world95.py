"""Full LE world stages for the native Windows CTR distribution."""
from pathlib import Path
import mmap
import shutil
import struct
import sys
import zlib

import convert_all as vita


WORLD = ("world_tamriel world_tamriel_batched worlds interiors landhide lights cellwater meshes textures "
         "meshes_lodblk collision scripts worldmap stars_tex").split()
SIDE_FILES = "height26.bin clouds26.bin sky184.bin water25.bin ridge74.bin land55.bin rooms95.bin".split()
HERE = Path(__file__).resolve().parent
MAX_MAPS = 9215


def finish_sky184(path, panorama):
    """Reserve the last 64 KiB for the no-weather RGB565 backdrop."""
    data = panorama.read_bytes()
    if len(data) != 1024*512*2 or path.stat().st_size != 4+960*1024:
        raise ValueError("Invalid sky texture size")
    # Each Morton-ordered 8x8 source tile contains four contiguous 4x4 blocks.
    # Retile the reduced image for the 256x128 PICA texture.
    result = bytearray(256*128*2)
    spread = (0, 1, 4, 5, 16, 17, 20, 21)
    for i, block in enumerate(struct.iter_unpack("<16H", data)):
        x = i//4 % 128*2 + i%2
        y = i//512*2 + i//2%2
        dst = (y//8*32+x//8)*64 + spread[x%8] + 2*spread[y%8]
        rgb = sum(((sum((p >> s) & mask for p in block)+8)//16) << s
                  for s, mask in ((11,31), (5,63), (0,31)))
        struct.pack_into("<H", result, dst*2, rgb)
    with path.open("ab") as out:
        out.write(result)


def entries(data):
    magic, version, header, count, toc = struct.unpack_from("<4sHHI4xQ", data)
    if (magic, version, header) != (b"OSKP", 1, 64) or not count or toc+32*count > len(data):
        raise ValueError("Invalid OSKP header")
    previous = -1
    for i in range(count):
        key, pos, size, kind = struct.unpack_from("<QQI4xH", data, toc+32*i)
        if key <= previous or pos < 64 or pos % 64 or pos+size > toc:
            raise ValueError(f"Invalid OSKP entry {i}")
        previous = key
        yield key, pos, size, kind


def chargen_map(tex):
    """Convert one OSKT mip to a maps58 record body, including derived skin maps."""
    import numpy as np
    from PIL import Image
    from fx95 import SPREAD

    magic, version, flags, w, h, levels, fmt, layout, start, size = struct.unpack_from(
        "<4s4H3B5xII", tex)
    if (magic != b"OSKT" or version != 1 or flags & 1 or fmt not in (1, 2, 3, 6)
            or layout not in (0, 1) or not 1 <= levels <= 16 or start < 128 or start+size > len(tex)):
        raise ValueError("Unsupported chargen OSKT")
    mip = 0
    while max(w, h) > 128 and mip+1 < levels:
        w, h = max(1, w//2), max(1, h//2)
        mip += 1
    if any(n < 8 or n > 128 or n & (n-1) for n in (w, h)):
        raise ValueError(f"Unsupported chargen mip {w}x{h}")
    offset, = struct.unpack_from("<I", tex, 28+4*mip)
    bw, bh, stride = (w, h, 4) if fmt == 6 else (w//4, h//4, 8 if fmt == 1 else 16)
    if offset+bw*bh*stride > size:
        raise ValueError("Truncated chargen mip")
    blocks = np.frombuffer(tex, "u1", bw*bh*stride, start+offset).reshape(-1, stride)
    if layout == 0:
        # GXM interleaves y first, in squares along the longer block axis.
        y, x = np.indices((bh, bw))
        side = min(bw, bh)
        index = ((x if bw > bh else y)//side)*side**2
        for i in range(side.bit_length()-1):
            index |= ((y >> i & 1) | (x >> i & 1) << 1) << (2*i)
        blocks = blocks[index]
    if fmt == 6:
        rgba = blocks.reshape(h, w, 4)
    else:
        rgba = np.asarray(Image.frombytes("RGBA", (w, h), blocks.tobytes(), "bcn", fmt))
    r, g, b, a = rgba.astype("<u2").transpose(2, 0, 1)
    rgb = bool(np.all(a == 255))
    if rgb:
        pixels = (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)
    else:
        pixels = (r >> 4) << 12 | (g >> 4) << 8 | (b >> 4) << 4 | (a >> 4)
    # PICA interleaves x first within each row-major 8x8 tile.
    y, x = np.indices((h, w))
    spread = np.array(SPREAD)
    tiled = np.empty(w*h, dtype="<u2")
    tiled[(y//8*(w//8)+x//8)*64 + spread[x%8] + 2*spread[y%8]] = pixels
    return struct.pack("<III", w, h, rgb) + tiled.tobytes()


def append_chargen_maps(root):
    # osk-maps skips normals and composite paths. Keep existing map IDs and
    # source the remaining keys directly from the same package as chargen.
    with (root/"maps58.bin").open("r+b") as maps:
        count, = struct.unpack("<I", maps.read(4))
        if not 0 < count <= MAX_MAPS:
            raise ValueError(f"{count} textures: CTR load_maps requires 1..{MAX_MAPS}")
        keys = set()
        for _ in range(count):
            key, w, h, _rgb = struct.unpack("<QIII", maps.read(20))
            keys.add(key)
            maps.seek(w*h*2, 1)
        pak = (root/"chargen_tex.osk").read_bytes()
        missing = [(k,p,n) for k,p,n,_ in entries(pak) if k not in keys]
        total = count+len(missing)
        if total > MAX_MAPS:
            raise ValueError(f"{count} maps + {len(missing)} chargen textures exceed MAX_MAPS={MAX_MAPS}")
        extra = bytearray()
        for key, pos, size in missing:
            extra.extend(struct.pack("<Q", key))
            extra.extend(chargen_map(pak[pos:pos+size]))
        maps.write(extra)
        maps.seek(0)
        maps.write(struct.pack("<I", total))
        return len(missing), total


def check_batches(src, dst, overlay):
    """Prove that stripping OSBT and bit 10 recovers the original collision inputs."""
    with src.open("rb") as a, dst.open("rb") as b, mmap.mmap(a.fileno(),0,access=mmap.ACCESS_READ) as old, \
            mmap.mmap(b.fileno(),0,access=mmap.ACCESS_READ) as new:
        original = {key:(p,n,k) for key,p,n,k in entries(old)}
        merged = {key:(p,n,k) for key,p,n,k in entries(new)}
        if not overlay and not original.keys() <= merged.keys():
            raise ValueError("Batch pass dropped world entries")
        for key,(pos,size,kind) in merged.items():
            if kind == 1 and key not in original:
                continue
            start,length,typ = original[key]
            restored = bytearray(new[pos:pos+length])
            if kind == 3 and size > length:
                table, = struct.unpack_from("<I", restored, 152)
                magic,count,indices,total = struct.unpack_from("<4sIII",new,pos+table)
                if magic != b"OSBT" or table < length or indices+total*2 > size:
                    raise ValueError("Invalid batch table")
                for j in range(count):
                    mesh, = struct.unpack_from("<Q",new,pos+table+16+j*96)
                    if merged[mesh][2] != 1:
                        raise ValueError("Missing batch mesh")
                struct.pack_into("<I",restored,152,0)
                refs,off = struct.unpack_from("<II",restored,48)
                for idx, in struct.iter_unpack("<H",new[pos+indices:pos+indices+2*total]):
                    flags = off+idx*104+10
                    if idx >= refs or struct.unpack_from("<H",restored,flags)[0] & ~4 != 1024:
                        raise ValueError("Unsafe batched ref")
                    restored[flags+1] &= ~4
            if kind != typ or size < length or restored != old[start:start+length]:
                raise ValueError(f"Batch pass changed source data: {key:016x}")


def room_block(cell, ext):
    """Match build_rooms()'s OSKX ordering. No camera-specific visibility baked in."""
    import numpy as np
    n,p,nlinks,links = struct.unpack_from("<4I",ext,160)
    if p+n*84 > len(ext) or links+nlinks*4 > len(ext):
        raise ValueError("Invalid OSKX primitives")
    prims = [struct.unpack_from("<I2xBxII3f12f",ext,p+i*84) for i in range(n)]
    rooms = [r for r in prims if r[1]==1]
    portals = [r for r in prims if r[1]==2]
    order = {r[0]:i for i,r in enumerate(rooms)}
    if not rooms or len(order)!=len(rooms) or len(rooms)>64 or len(portals)>512:
        return None
    direct = [0]*len(rooms)
    edges = [0]*len(rooms)
    pairs = bytearray()
    for i,r in enumerate(rooms):
        if r[2]+r[3] > nlinks:
            return None
        for j in struct.unpack_from(f"<{r[3]}I",ext,links+r[2]*4):
            if j not in order:
                return None
            direct[i] |= 1<<order[j]
            direct[order[j]] |= 1<<i
    for ref,_,a,b,*_ in portals:
        if a not in order or b not in order:
            return None
        i,j = order[a],order[b]
        pairs.extend(struct.pack("<IBBxx",ref,i,j))
        edges[i] |= 1<<j
        edges[j] |= 1<<i
    if not portals and not any(direct):
        return None
    reach = [a|b|(1<<i) for i,(a,b) in enumerate(zip(direct,edges))]
    for k in range(len(rooms)):
        for i in range(len(rooms)):
            if reach[i] & (1<<k):
                reach[i] |= reach[k]
    nr,ro,_,_,nl,lo = struct.unpack_from("<6I",cell,48)
    spheres = np.concatenate((np.ndarray((nr,4),"<f4",cell,ro+88,strides=(104,4)),
                              np.ndarray((nl,4),"<f4",cell,lo+4,strides=(28,4))))
    masks = np.zeros(nr+nl,dtype="<u8")
    block = bytearray(struct.pack("<4I",len(rooms),len(portals),nr,nl))
    for i,r in enumerate(rooms):
        block.extend(struct.pack("<I4xQQ",r[0],direct[i],reach[i]))
        m = np.array(r[7:]).reshape(3,4)
        axes = m[:,:3]
        scale = np.linalg.norm(axes,axis=0)
        if np.any(scale<1e-6) or not np.isfinite(m).all():
            return None
        # Conservative sphere vs oriented box, including the engine's 32-unit margin.
        delta = np.abs((spheres[:,:3]-m[:,3])@(axes/scale))-np.abs(r[4:7])*scale
        hit = (np.maximum(delta,0)**2).sum(axis=1) <= (np.maximum(spheres[:,3],0)+32.125)**2
        masks[hit] |= np.uint64(1<<i)
    return block+pairs+masks.tobytes()


def build_rooms(root, echo):
    data = (root/"interiors.osk").read_bytes()
    cells = {key:data[p:p+n] for key,p,n,k in entries(data) if k==3}
    blocks = []
    rooms = portals = refs = lights = 0
    for _,p,n,k in entries(data):
        if k != 7 or data[p:p+4]!=b"OSKX":
            continue
        ext = data[p:p+n]
        key, = struct.unpack_from("<Q",ext,8)
        cell = cells[key]
        block = room_block(cell,ext)
        if block:
            r,t,a,b = struct.unpack_from("<4I",block)
            rooms += r
            portals += t
            refs += a
            lights += b
            blocks.append((key,zlib.crc32(cell),zlib.crc32(ext),block))
    if not blocks:
        raise ValueError("No complete room graphs")
    echo(f"rooms95: {len(blocks)}/{len(cells)} interiors, {rooms} rooms, {portals} portals, {refs} refs, {lights} lights")
    with (root/"rooms95.bin").open("wb") as out:
        out.write(struct.pack("<4sIII",b"R095",1,len(blocks),24))
        pos = 16+24*len(blocks)
        for key,c,x,block in sorted(blocks):
            out.write(struct.pack("<QIIII",key,c,x,pos,len(block)))
            pos += len(block)
        for *_,block in sorted(blocks):
            out.write(block)


def pvs_placeholders164(records, worlds):
    """Mask levelled item proxies only in a private copy for osk-pvs."""
    with records.open("rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as data:
        for _, pos, size, _ in entries(data):
            if data[pos+8:pos+12] != b"XLIB":
                continue
            n, stride, keys, rows = struct.unpack_from("<4I", data, pos+12)
            if stride != 8 or keys+4*n > size or rows+stride*n > size:
                raise ValueError("Invalid XLIB table")
            ids = {struct.unpack_from("<I", data, pos+keys+4*i)[0] for i in range(n)
                   if struct.unpack_from("<I", data, pos+rows+stride*i)[0]}
            break
        else:
            raise ValueError("Missing XLIB table for city visibility")
    masked = 0
    with worlds.open("r+b") as f, mmap.mmap(f.fileno(), 0) as data:
        for _, pos, size, _ in entries(data):
            if data[pos:pos+4] != b"OSKC":
                continue
            count, offset = struct.unpack_from("<II", data, pos+48)
            if offset+104*count > size:
                raise ValueError("Invalid OSKC references")
            for i in range(count):
                ref = pos+offset+i*104
                if struct.unpack_from("<I", data, ref)[0] in ids:
                    # OSK_REFF_MARKER: skipped as both occluder and target.
                    # osk_pvs_refs_hash still sees the original mesh and XYZ.
                    data[ref+11] |= 1
                    masked += 1
    return masked


def contact186(world, meshes, echo=print):
    """Add local static contact to light95's LAND loss, on its private output."""
    import numpy as np
    with Path(meshes).open("rb") as mf, mmap.mmap(mf.fileno(), 0, access=mmap.ACCESS_READ) as models, \
            Path(world).open("r+b") as wf, mmap.mmap(wf.fileno(), 0) as data:
        names, length = struct.unpack_from("<QI", models, 24)
        if not names or names+length > len(models):
            raise ValueError("Missing CTR mesh names")
        allowed = {}
        toc, = struct.unpack_from("<Q", models, 16)
        for i, (key, p, size, _) in enumerate(entries(models)):
            off, = struct.unpack_from("<I", models, toc+32*i+28)
            if off >= length or models[p:p+4] != b"OSKM":
                continue
            name = models[names+off:names+min(off+256, length)].split(b"\0", 1)[0].lower()
            tree = name.startswith(b"meshes/landscape/trees/")
            if tree or name.startswith((b"meshes/landscape/rocks/", b"meshes/landscape/dirtcliffs/",
                                        b"meshes/architecture/", b"meshes/dungeons/", b"meshes/clutter/stockade/")):
                allowed[key] = (p, size, tree)

        quads, placements = [], {}
        for _, p, size, _ in entries(data):
            magic = data[p:p+4]
            if magic == b"OSKL":
                version, fmt, wid, gx, gy = struct.unpack_from("<HHIhh", data, p+4)
                sx, sy, sz, bx, by, bz = struct.unpack_from("<6f", data, p+24)
                if (version, fmt, wid, sx, sy, bx, by) != (1, 4, 60, .25, .25, gx*4096, gy*4096):
                    raise ValueError("Unexpected Tamriel terrain")
                for q in range(4):
                    vo, = struct.unpack_from("<I", data, p+96+56*q)
                    if vo < 296 or vo+289*16 > size:
                        raise ValueError("Invalid terrain vertices")
                    quads.append((gx*32+(q&1)*16, gy*32+(q>>1)*16, p+vo, sz, bz))
            elif magic == b"OSKC":
                count, ro, nm, mo = struct.unpack_from("<4I", data, p+48)
                if ro+104*count > size or mo+8*nm > size:
                    raise ValueError("Invalid Tamriel cell")
                keys = struct.unpack_from(f"<{nm}Q", data, p+mo)
                for r in range(p+ro, p+ro+104*count, 104):
                    index, flags = struct.unpack_from("<HH", data, r+8)
                    # Skip disabled, light, door, activator, container, marker
                    # and enable-parent references. Batched refs retain world transforms.
                    if index < nm and not flags & 0x37a and keys[index] in allowed:
                        placements.setdefault(keys[index], []).append(struct.unpack_from("<12f", data, r+40))

        # A single grid gives both copies of each shared edge the same shadow.
        xs, ys = zip(*((x, y) for x, y, *_ in quads))
        ox, oy = min(xs), min(ys)
        width, height = max(xs)-ox+17, max(ys)-oy+17
        if width*height > 32000000:
            raise ValueError("Unexpected Tamriel extent")
        z = np.full((height, width), np.nan, np.float32)
        for x, y, p, scale, bias in quads:
            raw = np.ndarray((17,17), "<i2", data, p+4, (272,16))
            z[y-oy:y-oy+17, x-ox:x-ox+17] = raw*scale+bias
            del raw
        shadow = np.zeros_like(z)
        for key, transforms in placements.items():
            p, size, tree = allowed[key]
            version, fmt, nv, _, _, _, stride, flags = struct.unpack_from("<HHII4H", models, p+4)
            # OSK_MESH_F_LODS adds index tables, leaving the static vertices intact.
            if version != 1 or fmt not in (1,2) or not nv or stride != (20 if fmt == 1 else 24) or flags & ~2:
                continue
            vo, = struct.unpack_from("<I", models, p+96)
            if vo+nv*stride > size:
                raise ValueError("Invalid contact mesh")
            decode = np.array(struct.unpack_from("<6f", models, p+64), dtype=np.float32)
            points = np.ndarray((nv,3), "<i2", models, p+vo, (stride,2))
            # Bound work for dense models. Sample actual geometry, not the
            # bounding sphere: leaves and high bridges must not stain LAND.
            points = points[::(nv+255)//256]*decode[:3]+decode[3:]
            matrices = np.asarray(transforms, np.float32).reshape(-1,3,4)
            for start in range(0, len(matrices), 512):
                m = matrices[start:start+512]
                xyz = (m[:,:,:3] @ points.T + m[:,:,3:]).transpose(1,0,2).reshape(3,-1)
                x, y = xyz[0]/128-ox, xyz[1]/128-oy
                ix, iy = np.rint(x).astype(int), np.rint(y).astype(int)
                ground = z[iy.clip(0,height-1), ix.clip(0,width-1)]
                dz = xyz[2]-ground
                near = (dz > -64) & (dz < 224)
                if not near.any():
                    continue
                x, y, ix, iy = x[near], y[near], ix[near], iy[near]
                strength = np.minimum(1, (224-dz[near])/144) * np.minimum(1, (64+dz[near])/64)
                radius = 1.45 if tree else 1.2
                for dy in (-1,0,1):
                    for dx in (-1,0,1):
                        u, v = ix+dx, iy+dy
                        weight = 1-((u-x)**2+(v-y)**2)/(radius*radius)
                        mask = (weight>0) & (u>=0) & (u<width) & (v>=0) & (v<height)
                        np.maximum.at(shadow, (v[mask],u[mask]), (strength*weight**2)[mask])
        changed = 0
        for x, y, p, _, _ in quads:
            loss = np.ndarray((17,17), "u1", data, p+11, (272,16))
            contact = shadow[y-oy:y-oy+17, x-ox:x-ox+17]
            extra = np.rint((255-loss)*.88*contact).astype("u1")
            changed += np.count_nonzero(extra)
            loss += extra
            del loss
        echo(f"CTR186: contact AO on {changed}/{len(quads)*289} LAND vertices")


class World(vita.Converter):
    def stage_pvs(self):
        worlds = Path(self.o("worlds.osk"))
        original = Path(self.w)/"original164.osk"
        original.parent.mkdir(exist_ok=True)
        worlds.rename(original)
        try:
            shutil.copyfile(original, worlds)
            masked = pvs_placeholders164(Path(self.o("records.osk")), worlds)
            self.echo(f"City visibility: excluded {masked} levelled references")
            super().stage_pvs()
        finally:
            original.replace(worlds)

    def world_passes(self):
        # Unlike Vita's default selection, include even the test and FX worldspaces.
        w = (self.t("osk-world"), "--lang", self.lang, "--data", self.data)
        o = self.o
        self.run(*w, "--mesh-variants", o("mesh_variants.txt"))
        self.run(*w, "--world", "Tamriel", "--whole", "--out", o("world_tamriel.osk.tmp"))
        self.publish("world_tamriel.osk")
        self.run_tee(o("logs/worlds_list.txt"), *w, "--all-worlds", "--exclude-worlds", "Tamriel",
                     "--exclude-pak", o("world_tamriel.osk"), "--out", o("worlds.osk.tmp"))
        self.publish("worlds.osk")
        self.run(*w, "--all-interiors", "--out", o("interiors.osk.tmp"))
        self.publish("interiors.osk")
        for flag, name in (("--land-hide", "landhide"), ("--lights", "lights")):
            self.run(*w, flag, o(name+".osk.tmp"))
            self.publish(name+".osk")

    def stage_full_world(self):
        self.stage_world()
        self.stage_meshes()
        self.stage_world2()
        self.stage_waters()
        self.stage_lodblk()
        self.stage_collision()
        self.run(self.t("osk-physics"), "--data", self.data, *self.mesh_lists(),
                 "--list", self.o("items.txt"), "--out", self.o("physics.osk"), *self.th)
        self.stage_navmesh()
        self.stage_scripts()
        self.stage_worldmap()
        self.stage_batches()
        build_rooms(Path(self.out), self.echo)

    def stage_batches(self):
        for name in ("world_tamriel", "worlds"):
            src = Path(self.o(name+".osk"))
            dst = src.with_name(name+"_batched.osk")
            # Only Tamriel has a separate overlay mount. Other worlds carry
            # their own batches in the normal worlds.osk.
            overlay = ["--overlay"] if name == "world_tamriel" else []
            self.run(self.t("osk-batch"), "--ctr-static", "--data", self.data, "--world", src,
                     "--meshes", self.o("meshes.osk"), "--out", dst, *overlay,
                     "--no-lod", "--max-tris", "500", "--min-refs", "3", "--split", "4")
            check_batches(src, dst, bool(overlay))
            if not overlay:
                dst.replace(src)

    def stage_light95(self):
        profile = getattr(getattr(self, "options95", None), "profile", "Balanced")
        for stem in ("meshes", "world_tamriel", "world_tamriel_batched", "worlds"):
            name = stem+".osk"
            self.run(self.t("osk-light95"), profile, self.o(name), self.o(name+".tmp"))
            if stem == "world_tamriel":
                contact186(self.o(name+".tmp"), self.o("meshes.osk"), self.echo)
            self.publish(name)

    def build_maps(self):
        # Retain interface/FX keys and their order. Discover world assets from
        # this installation, including LOD and material swap variants.
        original = self.read_lines(Path(self.lists)/"list93.txt")
        paths = set()
        for path in Path(self.out).rglob("*.txt"):
            if "report" not in path.name and ("textures" in path.name or path.name.endswith("_tex.txt")):
                paths.update(s.strip().lower() for s in self.read_lines(path)
                             if s.lower().endswith(".dds") and "|" not in s)
        self.write_lines(self.o("maps95.txt"), original + sorted(paths.difference(original)))
        self.run(self.t("osk-maps"), self.data, self.o("maps95.txt"), self.o("maps58.bin"))
        self.run(self.t("osk-maps"), self.data, self.o("maps95.txt"), self.o("detail187.bin"), "--detail187")
        added, total = append_chargen_maps(Path(self.out))
        self.echo(f"maps58: added {added} chargen textures, {total}/{MAX_MAPS} maps")

    def build_land(self):
        root = Path(self.out)
        work = Path(self.scratch("horizon"))
        (work/"visual29").mkdir()
        self.run(self.t("osk-ctr"), self.data, "RidgeMaterials", work/"visual29/materials.bin")
        land_grid(root, work)
        self.run(sys.executable, HERE/"skyline.py", work, root, "--terrain", "--land-grid")
        self.run(sys.executable, HERE/"ridges.py", "--land-grid", work)
        (work/"world29/ridge74.bin").replace(root/"ridge74.bin")
        self.run(self.t("osk-ctr"), self.data, "Sky184", root/"sky184.bin")
        finish_sky184(root/"sky184.bin", root/"clouds26.bin")
        for name, size in (("height26",469*369*6), ("ridge74",1024*1024*2),
                           ("clouds26",1024*512*2), ("water25",128*128*2), ("land55",4+120*32776)):
            if (root/(name+".bin")).stat().st_size != size:
                raise ValueError("Bad CTR backdrop size: "+name)


def land_grid(root, work):
    """Decode OSKL directly; no dependency on legacy Riverwood region files."""
    from bakes import bake55
    import numpy as np
    from PIL import Image

    grid = np.full((737,937), np.nan, dtype="f4")
    biome = np.zeros((736,936,3), dtype="f4")
    index = (root/"maps58.idx").read_bytes()
    offsets = {k:(pos,w,h,rgb) for k,pos,w,h,rgb in struct.iter_unpack("<QIHHI",index[4:])}
    maps, means, missing = {}, {}, {}
    with (root/"maps58.bin").open("rb") as pixels, (root/"world_tamriel.osk").open("rb") as pak, \
            mmap.mmap(pak.fileno(),0,access=mmap.ACCESS_READ) as data, (root/"land55.bin").open("wb") as out:
        out.write(struct.pack("<I",120))
        def layer(key):
            if key not in offsets:
                return (255,255,255)
            if key not in maps:
                pos,w,h,rgb = offsets[key]
                pixels.seek(pos)
                raw = np.frombuffer(pixels.read(w*h*2),"<u2")[bake55.tiled_index(w,h)]
                bits = ((11,31),(5,63),(0,31)) if rgb else ((12,15),(8,15),(4,15))
                colour = np.stack([((raw>>s)&m)/m for s,m in bits],axis=2).astype("f4")
                maps[key] = (colour,w,h)
                means[key] = colour.mean(axis=(0,1))*255
            return means[key]

        for _,pos,size,kind in entries(data):
            if kind != 4:
                continue
            block = data[pos:pos+size]
            t, = bake55.scan_terrains(block)
            gx,gy = t["gx"],t["gy"]
            x,y = (gx+56)*8,(gy+41)*8
            if not (0 <= x < 936 and 0 <= y < 736):
                continue
            for q,(keys,vo,wo,n,_) in enumerate(t["quads"]):
                i,j = x+(q&1)*4,y+(q>>1)*4
                z = np.ndarray((17,17),"<i2",block,vo+4,strides=(272,16))
                grid[j:j+5,i:i+5] = z[::4,::4]*t["pos_scale"][2]+t["pos_bias"][2]
                weights = np.ndarray((17,17,4),"u1",block,wo)[2::4,2::4].astype("f4")/255
                colours = np.array([layer(k) for k in keys],dtype="f4")
                biome[j:j+4,i:i+4] = colours[0]+weights@(colours[1:]-colours[0])
                # The optional high-detail cache has exactly 120 slots on CTR.
                # Elsewhere land_gpu.h samples layer_keys directly from maps58.
                if 3 <= gx <= 7 and -14 <= gy <= -9:
                    out.write(struct.pack("<hhI",gx,gy,q))
                    out.write(bake55.bake_quadrant(block,t,q,maps,missing).tobytes())
    if not np.isfinite(grid).all():
        raise ValueError("Incomplete Tamriel horizon LAND grid")
    np.save(work/"land-grid.npy",grid)
    Image.fromarray(np.clip(biome[::-1],0,255).astype("u1")).save(work/"visual29/biomes.png")
