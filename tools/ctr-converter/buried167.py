"""Experimental Tamriel render-only batch pruning, after lighting."""
from pathlib import Path
import mmap
import shutil
import struct
import tempfile
import numpy as np
from world95 import entries


def planes(grid):
    """Lower affine bounds for all LAND levels, in each 4x4 tile."""
    blocks = np.lib.stride_tricks.sliding_window_view(grid, (5, 5))[::4, ::4]
    y, x = np.indices((5, 5)) - 2
    dx = (blocks*x).sum((2, 3))/50
    dy = (blocks*y).sum((2, 3))/50
    z = (blocks-dx[..., None, None]*x-dy[..., None, None]*y).min((2, 3))
    return np.stack((dx, dy, z), axis=-1)


def buried(points, triangles, bounds):
    # All three LAND tessellations stay inside the same convex 512-unit
    # square. An affine lower bound at every LAND vertex also bounds every
    # interpolated point. Reject faces crossing any tile edge or seam.
    xy = points[:, :2]
    tile = np.floor(xy/512).astype(np.int32)
    local = xy-tile*512
    inside = ((tile >= 0) & (tile < 8) & (local > 2) & (local < 510)).all(axis=1)
    x, y = tile.clip(0, 7).T
    slope = bounds[y, x]
    floor = slope[:, 2]+((local/128-2)*slope[:, :2]).sum(axis=1)
    below = inside & (points[:, 2]+32 < floor)
    group = (y*8+x)[triangles]
    return below[triangles].all(axis=1) & (group == group[:, :1]).all(axis=1)


def terrain(data, pos, size, gx, gy):
    if size < 296 or struct.unpack_from("<HHIhh", data, pos+4) != (1, 4, 60, gx, gy):
        raise ValueError("Invalid Tamriel LAND")
    sx, sy, sz, bx, by, bz, io, ni = struct.unpack_from("<6fII", data, pos+24)
    if (sx, sy, bx, by) != (.25, .25, gx*4096, gy*4096) or ni != 1536 or io+2*ni > size:
        raise ValueError("Unexpected LAND grid")
    faces = np.ndarray((512, 3), "<u2", data, pos+io).astype(int)
    if faces.max() >= 289:
        raise ValueError("Invalid LAND index")
    # Each unit square must contain two complementary half squares.
    x, y = faces%17, faces//17
    if not ((np.ptp(x, axis=1)==1) & (np.ptp(y, axis=1)==1)).all():
        raise ValueError("Unexpected LAND triangles")
    cell = y.min(axis=1)*16+x.min(axis=1)
    corner = (x-x.min(axis=1)[:, None])+2*(y-y.min(axis=1)[:, None])
    if not (np.diff(np.sort(corner, axis=1),axis=1)>0).all():
        raise ValueError("Degenerate LAND triangle")
    masks = (1 << corner).sum(axis=1)
    if not np.isin(masks, [7,11,13,14]).all() or not (np.bincount(cell, minlength=256)==2).all():
        raise ValueError("Incomplete LAND")
    pairs = masks[cell.argsort()].reshape(-1, 2)
    if not (((pairs[:,0]^pairs[:,1]) == 9) | ((pairs[:,0]^pairs[:,1]) == 6)).all():
        raise ValueError("LAND gap")
    out = np.empty((8, 8, 3))
    row, col = np.indices((17,17))
    for q in range(4):
        off, = struct.unpack_from("<I", data, pos+96+56*q)
        if off+289*16 > size:
            raise ValueError("Invalid LAND vertices")
        v = np.ndarray((17,17,3), "<i2", data, pos+off, (272,16,2))
        i, j = q%2, q//2
        if not (v[:,:,0] == (col+i*16)*512).all() or not (v[:,:,1] == (row+j*16)*512).all():
            raise ValueError("Nonregular LAND")
        out[j*4:j*4+4,i*4:i*4+4] = planes(v[:,:,2].astype(float)*sz+bz)
    return out


def prune(data, pos, size, shift, bounds):
    version, fmt, nv, ni, ns, nm, stride, flags = struct.unpack_from("<HHII4H", data, pos+4)
    if version != 1 or fmt not in (1,2) or flags or stride != (20 if fmt==1 else 24):
        return 0, 0, 0
    so, mo, vo, io = struct.unpack_from("<4I", data, pos+88)
    if not (112 <= so <= so+36*ns <= mo <= mo+112*nm <= vo <= vo+nv*stride <= io <= io+ni*2 <= size):
        raise ValueError("Invalid batch layout")
    scale = np.array(struct.unpack_from("<3f", data, pos+64))
    bias = np.array(struct.unpack_from("<3f", data, pos+76))+shift
    vc = ic = 0
    for i in range(ns):
        sub = pos+so+i*36
        v,n,a,b,mat,bits = struct.unpack_from("<4I2H", data, sub)
        if v!=vc or a!=ic or v+n>nv or a+b>ni or b%3 or mat>=nm:
            raise ValueError("Invalid batch part")
        vc += n
        ic += b
    if (vc,ic)!=(nv,ni):
        raise ValueError("Incomplete batch")
    vc = ic = 0
    for i in range(ns):
        sub = pos+so+i*36
        v,n,a,b,mat,bits = struct.unpack_from("<4I2H", data, sub)
        src = pos+vo+v*stride
        xyz = np.ndarray((n,3), "<i2", data, src, (stride,2))*scale+bias
        tri = np.ndarray((b//3,3), "<u2", data, pos+io+a*2)
        if not n or not b or tri.max()>=n:
            raise ValueError("Invalid batch indices")
        keep = ~buried(xyz, tri, bounds)
        # Preserve nonempty ranges and original material ordering.
        if bits & ~8 or not keep.any() or keep.all():
            used = np.arange(n)
            new = tri.tobytes()
        else:
            used, remap = np.unique(tri[keep].ravel(), return_inverse=True)
            new = remap.astype("<u2").tobytes()
        verts = np.ndarray(n, f"V{stride}", data, src)[used].tobytes()
        data[pos+vo+vc*stride:pos+vo+vc*stride+len(verts)] = verts
        data[pos+io+ic*2:pos+io+ic*2+len(new)] = new
        struct.pack_into("<4I", data, sub, vc,len(used),ic,len(new)//2)
        vc += len(used)
        ic += len(new)//2
    struct.pack_into("<II", data, pos+8, vc, ic)
    return ni//3, (ni-ic)//3, nv-vc


def split_mesh(blob, split):
    """Split only at disjoint vertex ranges. Preserve draw order, indices' winding and vertex bytes."""
    nv,ni,ns,nm,stride,flags = struct.unpack_from("<II4H",blob,8)
    so,mo,vo,io = struct.unpack_from("<4I",blob,88)
    if flags or so!=112 or blob[104:112]!=bytes(8):
        return blob,0
    scale = np.array(struct.unpack_from("<3f",blob,64))
    bias = np.array(struct.unpack_from("<3f",blob,76))
    xyz = np.ndarray((nv,3),"<i2",blob,vo,(stride,2))*scale+bias
    idx = np.frombuffer(blob,"<u2",ni,io).copy()
    parts = []
    for i in range(ns):
        sub = blob[so+36*i:so+36*i+36]
        v,n,a,b,mat,bits = struct.unpack_from("<4I2H",sub)
        if not split or bits & ~8 or b<768 or len(parts)+ns-i>=32:
            parts.append(sub)
            continue
        faces = idx[a:a+b].reshape(-1,3)
        left = np.maximum.accumulate(faces.max(axis=1)).astype(int)+1
        right = np.minimum.accumulate(faces.min(axis=1)[::-1])[::-1]
        cuts = np.flatnonzero(left[:-1]==right[1:])+1
        cuts = cuts[(cuts>=64)&(cuts<=len(faces)-64)]
        if not cuts.size:
            parts.append(sub)
            continue
        def sphere(points):
            c = ((points.max(axis=0)+points.min(axis=0))/2).astype("<f4")
            return (*c, float(np.linalg.norm(points-c,axis=1).max()+1))
        radius = sphere(xyz[v:v+n])[3]
        best = radius*.73
        choice = None
        for cut in cuts[np.argsort(abs(cuts-len(faces)/2))[:12]]:
            mid = left[cut-1]
            l,r = sphere(xyz[v:v+mid]),sphere(xyz[v+mid:v+n])
            cost = (l[3]*mid+r[3]*(n-mid))/n
            if cost<best and max(l[3],r[3])<radius*.92:
                choice,best = (cut,mid,l,r),cost
        if choice is None:
            parts.append(sub)
            continue
        cut,mid,l,r = choice
        faces[cut:] -= int(mid)
        parts.append(struct.pack("<4I2H4f",v,mid,a,cut*3,mat,bits,*l))
        parts.append(struct.pack("<4I2H4f",v+mid,n-mid,a+cut*3,b-cut*3,mat,bits,*r))
    result = bytearray(blob[:112])
    struct.pack_into("<H",result,16,len(parts))
    result.extend(b"".join(parts))
    for field,chunk in [(92,blob[mo:mo+nm*112]),(96,blob[vo:vo+nv*stride]),(100,idx.tobytes())]:
        result.extend(bytes(-len(result)%16))
        struct.pack_into("<I",result,field,len(result))
        result.extend(chunk)
    return result,len(parts)-ns


def repack(source, output, split, transform=split_mesh):
    added = 0
    with source.open("rb") as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data, output.open("xb") as dst:
        header = bytearray(data[:64])
        toc,names,length = struct.unpack_from("<3Q",header,16)
        rows = list(entries(data))
        table = bytearray(data[toc:toc+32*len(rows)])
        dst.write(header)
        for i,(_,p,n,k) in enumerate(rows):
            if struct.unpack_from("<H",table,i*32+26)[0]:
                raise ValueError("Compressed CTR batch")
            blob = data[p:p+n]
            if k==1:
                blob,extra = transform(blob,split)
                added += extra
            dst.write(bytes(-dst.tell()%64))
            struct.pack_into("<QII",table,32*i+8,dst.tell(),len(blob),len(blob))
            dst.write(blob)
        dst.write(bytes(-dst.tell()%64))
        struct.pack_into("<Q",header,16,dst.tell())
        dst.write(table)
        if names:
            struct.pack_into("<Q",header,24,dst.tell())
            dst.write(data[names:names+length])
        dst.seek(0)
        dst.write(header)
    return added


def prune_pack(root, path, echo):
    hide = (root/"landhide.osk").read_bytes()
    (_,p,n,_), = entries(hide)
    magic, version, stride, count = struct.unpack_from("<4sHHI", hide, p)
    if (magic,version,stride)!=(b"OSLH",1,12) or 16+count*12>n:
        raise ValueError("Invalid landhide")
    hidden = {(x,y) for world,x,y,mask in struct.iter_unpack("<IhhI", hide[p+16:p+16+count*12])
              if world==60 and mask}
    total = np.zeros(3, dtype=np.int64)
    changed = 0
    with (root/"world_tamriel.osk").open("rb") as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as land, \
         path.open("r+b") as g, mmap.mmap(g.fileno(),0) as data:
        grids = {struct.unpack_from("<hh",land,p+12):(p,n) for _,p,n,_ in entries(land)
                 if land[p:p+4]==b"OSKL"}
        meshes = {k:(p,n) for k,p,n,_ in entries(data) if data[p:p+4]==b"OSKM"}
        seen = set()
        for _,p,n,_ in entries(data):
            if data[p:p+4]!=b"OSKC":
                continue
            world,x,y = struct.unpack_from("<Ihh", data,p+12)
            t, = struct.unpack_from("<I",data,p+152)
            if not t:
                continue
            magic,count = struct.unpack_from("<4sI", data,p+t)
            if magic!=b"OSBT" or t+16+96*count>n or world!=60:
                raise ValueError("Invalid batch cell")
            bounds = None
            for i in range(count):
                at = p+t+16+96*i
                key,lod,*matrix = struct.unpack_from("<QQ12f",data,at)
                if key in seen or lod or key not in meshes:
                    raise ValueError("Expected unique static CTR batch")
                seen.add(key)
                if (x,y) in hidden or (x,y) not in grids:
                    continue
                m = np.array(matrix).reshape(3,4)
                if not np.array_equal(m[:,:3],np.eye(3)):
                    continue
                if bounds is None:
                    bounds = terrain(land,*grids[x,y],x,y)
                result = prune(data,*meshes[key],m[:,3]-[4096*x,4096*y,0],bounds)
                total += result
                if result[1]:
                    changed += 1
                    struct.pack_into("<I",data,at+92,result[0]-result[1])
    echo(f"CTR167: {changed}/{len(seen)} batches, removed {total[1]}/{total[0]} faces and {total[2]} vertices")


def bake(root, echo=print, split=True):
    root = Path(root)
    path = root/"world_tamriel_batched.osk"
    with tempfile.TemporaryDirectory(dir=root) as work:
        scratch = Path(work)/"input.osk"
        tmp = Path(work)/"output.osk"
        shutil.copyfile(path,scratch)
        prune_pack(root,scratch,echo)
        added = repack(scratch,tmp,split)
        tmp.replace(path)
    echo(f"CTR167: {added} additional independently culled parts, {path.stat().st_size} bytes")
