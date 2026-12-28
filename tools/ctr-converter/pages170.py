"""Build optional CTR static pages inside uncompressed OSKM records."""
from pathlib import Path
import struct
import sys
import numpy as np
from buried167 import repack


def page(blob, stats):
    if blob[:4] != b"OSKM":
        return blob, 0
    version, fmt, nv, ni, ns, nm, stride, flags = struct.unpack_from("<HHII4H", blob, 4)
    if version != 1 or flags not in (0,2) or (fmt, stride) not in ((1,20),(2,24)):
        return blob, 0
    so, mo, vo, io, r0, r1 = struct.unpack_from("<6I", blob, 88)
    if r1 or vo%16 or not (112 <= so <= so+36*ns <= mo <= mo+112*nm <= vo <= vo+nv*stride <= io <= io+ni*2 <= len(blob)):
        raise ValueError("Invalid or already converted batch")
    if (flags and not io+ni*2<=r0<=len(blob)-24) or (not flags and r0):
        raise ValueError("Invalid LOD offset")
    if vo != (mo+112*nm+15)&~15:
        raise ValueError("Unexpected padding before batch vertices")
    extra = bytearray((ns*4+19)&~15)
    extra[:4]=b"PG1C"
    count = 0
    for i in range(ns):
        v,n,a,b,m = struct.unpack_from("<4IH",blob,so+36*i)
        if v+n>nv or a+b>ni or m>=nm or b%3:
            raise ValueError("Invalid batch span")
        if n<32 or not b or 16*n+2*b>65536:
            continue
        if np.frombuffer(blob,"<u2",b,io+2*a).max()>=n:
            raise ValueError("Nonlocal page indices")
        offset, scale = np.frombuffer(blob,"<f4",4,mo+112*m+48).reshape(2,2)
        src = vo+v*stride
        uv = np.ndarray((n,2),"<f2",blob,src+12,(stride,2)).astype("f4")
        uv[~np.isfinite(uv)] = 0
        uv = uv*scale+offset
        uv[:,1] = 1-uv[:,1]
        if not np.isfinite(uv).all() or np.max(np.abs(uv))>=15.999:
            continue
        out = np.zeros((n,8),"<i2")
        out[:,:3] = np.ndarray((n,3),"<i2",blob,src,(stride,2))
        out[:,3] = 1
        out[:,6:] = np.rint(uv*2048)
        assert np.max(np.abs(out[:,6:]/2048-uv))<=1/4096
        struct.pack_into("<I",extra,4+4*i,len(extra))
        extra.extend(out.tobytes())
        stats[0]+=n
        stats[1]+=b
        count+=1
    if not count:
        return blob, 0
    result = bytearray(blob[:vo])+extra+blob[vo:]
    # reserved[1] must stay zero: osk_synth_kind reads it for ordinary meshes.
    struct.pack_into("<III",result,96,vo+len(extra),io+len(extra),r0+len(extra) if r0 else 0)
    return result,count


if __name__=="__main__":
    stats = [0,0]
    pages = repack(Path(sys.argv[1]),Path(sys.argv[2]),stats,page)
    print(pages,"pages,",stats[0],"vertices,",stats[1],"local indices")
