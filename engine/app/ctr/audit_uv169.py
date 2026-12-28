"""Measure CTR169 coordinate error in texels using original static mesh data."""
from collections import Counter
from pathlib import Path
import mmap
import struct
import sys
import numpy as np

root = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(root/"scripts"), str(root/"tools/ctr-converter")]
from world95 import entries


def audit(path, textures):
    scales, errors = Counter(), Counter()
    worst = (0,0,0)
    with path.open("rb") as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
        for key,p,n,k in entries(data):
            if k!=1 or data[p:p+4]!=b"OSKM":
                continue
            ver,fmt,nv,ni,ns,nm,stride = struct.unpack_from("<HHII3H",data,p+4)
            if ver!=1 or fmt not in (1,2):
                continue
            so,mo,vo = struct.unpack_from("<3I",data,p+88)
            assert max(so+ns*36,mo+nm*112,vo+nv*stride)<=n
            for i in range(ns):
                v,count,mat = struct.unpack_from("<II8xH",data,p+so+36*i)
                assert v+count<=nv and mat<nm
                at = p+mo+112*mat
                tex, = struct.unpack_from("<Q",data,at)
                if tex not in textures or not count:
                    continue
                uv = np.ndarray((count,2),"<f2",data,p+vo+v*stride+12,(stride,2)).astype("f4")
                uv[~np.isfinite(uv)]=0
                offset,scale = np.frombuffer(data,"<f4",4,at+48).copy().reshape(2,2)
                bound = np.abs(uv).max()*np.abs(scale)+np.abs(offset)
                bound[1]+=1
                exact = uv*scale+offset
                exact[:,1] = 1-exact[:,1]
                factor = 2048.
                if bound.max()*factor>32766:
                    scales["float"]+=count
                    errors[0]+=count
                    continue
                q = np.trunc(exact*factor+np.copysign(np.float32(.5),exact))
                assert np.max(np.abs(q))<=32767
                err = (np.abs(q/factor-exact)*textures[tex]).max(axis=1)
                scales[factor]+=count
                errors.update(dict(enumerate(np.bincount(np.searchsorted([0,.03125,.0625,.125,.25,.5],err)))))
                worst=max(worst,(float(err.max()),key,i))
    print(path.name,"vertices",sum(scales.values()),"scales",scales)
    print("texel error <=",list(zip([0,.03125,.0625,.125,.25,.5,"larger"],[int(errors[i]) for i in range(7)])))
    print("worst",worst[0],hex(worst[1]),worst[2])


if __name__=="__main__":
    idx = Path(sys.argv[1]).read_bytes()
    textures = {k:(w,h) for k,o,w,h,r in struct.iter_unpack("<QIHHI",idx[4:])}
    for path in sys.argv[2:]:
        audit(Path(path),textures)
