"""Bake optional, bounded RGB fill light from interior OSKC point lights."""
from pathlib import Path
import mmap
import struct
import numpy as np
from world95 import entries


def grid(lights):
    p = lights[:, :3]
    r = np.minimum(lights[:,3], 1536)
    for step in (96,128,160,192,256,320,384,512):
        lo = np.floor((p-r[:,None]).min(axis=0)/step).astype(int)
        hi = np.ceil((p+r[:,None]).max(axis=0)/step).astype(int)
        dims = hi-lo+1
        if dims.prod()<=65536:
            break
    else:
        return None
    field = np.zeros((*dims[::-1],3))
    for row,radius in zip(lights,r):
        center = row[:3]/step-lo
        low = np.maximum(0,np.floor(center-radius/step).astype(int))
        high = np.minimum(dims,np.ceil(center+radius/step).astype(int)+1)
        slices = tuple(slice(a,b) for a,b in zip(low[::-1],high[::-1]))
        z,y,x = np.ogrid[slices]
        d2 = ((x-center[0])**2+(y-center[1])**2+(z-center[2])**2)*(step/radius)**2
        weight = np.maximum(0,1-d2)**2 * min(2,row[8])
        field[slices] += weight[...,None]*(row[4:7]/255)**2
    # Soft saturation: extra colour at most +31% per channel.
    rgb = np.rint(80*field/(1+field)).astype('u1').tobytes()
    return (*map(int,lo*step),*map(int,dims),step),rgb


def bake(root, echo=print):
    root = Path(root)
    cells = {}
    with (root/"interiors.osk").open("rb") as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        for _,p,n,_ in entries(data):
            if data[p:p+4]!=b"OSKC":
                continue
            cell,world = struct.unpack_from("<II",data,p+8)
            count,off = struct.unpack_from("<II",data,p+64)
            if world or not count:
                continue
            if n<156 or off+28*count>n or count>4096:
                raise ValueError("Invalid light list")
            lights = np.array([struct.unpack_from("<4f4Bf",data,p+off+i*28+4) for i in range(count)])
            if not np.isfinite(lights).all() or np.abs(lights[:,:3]).max()>1e6:
                raise ValueError("Invalid light coordinates")
            lights = lights[(lights[:,3]>=64)&(lights[:,8]>0)&((lights[:,7].astype(int)&0x64)==0)]
            if len(lights):
                result = grid(lights)
                if result:
                    cells[cell] = result
    if not 0<len(cells)<=4096:
        raise ValueError("Invalid probe count")
    path = root/"probes168.bin"
    with path.open("wb") as out:
        out.write(struct.pack("<4sI",b"PRB1",len(cells)))
        offset = 8+32*len(cells)
        for cell,(meta,rgb) in sorted(cells.items()):
            row = struct.pack("<II3i4H",cell,offset,*meta)
            h = 2166136261
            for byte in row+rgb:
                h = ((h^byte)*16777619)&0xffffffff
            out.write(row+struct.pack("<I",h))
            offset += len(rgb)
        for _,rgb in (cells[k] for k in sorted(cells)):
            out.write(rgb)
    echo(f"CTR168: {len(cells)} interiors, {path.stat().st_size} bytes")
