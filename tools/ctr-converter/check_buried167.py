"""Verify the CTR167 conservative test and optionally compare original, cut and split packs."""
import mmap
from pathlib import Path
import struct
import sys
from contextlib import ExitStack
import numpy as np

sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"scripts"))
from buried167 import buried, planes, entries, terrain


def synthetic():
    rng = np.random.default_rng(167)
    for _ in range(100):
        z = rng.normal(100, 50, (17,17))
        p = planes(z)
        for y,x in np.ndindex(4,4):
            a,b,c = p[y,x]
            yy,xx = np.indices((5,5))-2
            assert (a*xx+b*yy+c <= z[y*4:y*4+5,x*4:x*4+5]+1e-9).all()
    bounds = np.tile(planes(np.zeros((17,17))), (2,2,1))
    points = np.array([[10,10,-33],[30,40,-33],[15,45,-33],[16,18,-32],
                       [515,12,-100],[1,40,-100],[-1,40,-100],[4100,22,-100]],float)
    assert buried(points,np.array([[0,1,i] for i in range(2,8)]),bounds).tolist()==[True]+[False]*5
    # A missing triangle, even on an otherwise regular grid, must prevent pruning.
    blob = bytearray(304+4*289*16+3072)
    io = len(blob)-3072
    struct.pack_into("<4sHHIhh",blob,0,b"OSKL",1,4,60,-1,2)
    struct.pack_into("<6fII",blob,24,.25,.25,.25,-4096,8192,-300,io,1536)
    for q in range(4):
        off = 304+q*289*16
        struct.pack_into("<I",blob,96+56*q,off)
        for j in range(289):
            struct.pack_into("<3h",blob,off+j*16,(j%17+q%2*16)*512,(j//17+q//2*16)*512,400)
    for j in range(256):
        a = j+j//16
        struct.pack_into("<6H",blob,io+j*12,a,a+1,a+18,a,a+18,a+17)
    assert (terrain(blob,0,len(blob),-1,2)[:,:,2]==-200).all()
    blob[io+6:io+12] = blob[io:io+6]
    try:
        terrain(blob,0,len(blob),-1,2)
    except ValueError as err:
        assert "gap" in str(err)
    else:
        raise AssertionError("LAND gap accepted")
    print("PASS: 1600 terrain tiles, clearance, seams and out-of-cell faces")


def parts(blob):
    nv,ni,ns,nm,stride = struct.unpack_from("<II3H",blob,8)
    so,mo,vo,io = struct.unpack_from("<4I",blob,88)
    assert io+ni*2<=len(blob)
    xyz = np.ndarray((nv,3),"<i2",blob,vo,(stride,2))*np.array(struct.unpack_from("<3f",blob,64))
    xyz += struct.unpack_from("<3f",blob,76)
    vertices = np.frombuffer(blob,f"V{stride}",nv,vo)
    idx = np.frombuffer(blob,"<u2",ni,io)
    vc = ic = 0
    for i in range(ns):
        v,n,a,b,mat,bits,*sphere = struct.unpack_from("<4I2H4f",blob,so+36*i)
        assert v==vc and a==ic and b%3==0 and n and b and mat<nm
        assert idx[a:a+b].max()<n
        vc += n
        ic += b
        yield (blob[mo+112*mat:mo+112*(mat+1)],bits),vertices[v:v+n],idx[a:a+b].reshape(-1,3),xyz[v:v+n],sphere
    assert vc==nv and ic==ni


def audit(original,cut,both):
    with ExitStack() as stack:
        def pack(path):
            f = stack.enter_context(path.open("rb"))
            d = stack.enter_context(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ))
            return d,{k:(p,n,t) for k,p,n,t in entries(d)}
        packs = [pack(path) for path in (original,cut,both)]
        assert packs[0][1].keys()==packs[1][1].keys()==packs[2][1].keys()
        removed = extra = 0
        for key,(_,_,kind) in packs[0][1].items():
            blobs = []
            for d,lookup in packs:
                pos,size,t = lookup[key]
                assert t==kind
                blobs.append(d[pos:pos+size])
            if kind!=1:
                assert blobs[1]==blobs[2]
                tmp = bytearray(blobs[1])
                table, = struct.unpack_from("<I",tmp,152)
                count, = struct.unpack_from("<I",tmp,table+4)
                for j in range(count):
                    at = table+16+j*96+92
                    tmp[at:at+4] = blobs[0][at:at+4]
                assert tmp==blobs[0]
                continue
            old,new,split = [list(parts(blob)) for blob in blobs]
            assert len(old)==len(new)
            extra += len(split)-len(new)
            j = 0
            for (mat,v,t,xyz,s),(m,w,u,q,r) in zip(old,new):
                assert mat==m and s==r
                removed += len(t)-len(u)
                before,after = v[t].tobytes(),w[u].tobytes()
                if before!=after:
                    # Check exact ordered vertex attributes, including duplicate faces.
                    stride = v.itemsize*3
                    seq = iter(before[k:k+stride] for k in range(0,len(before),stride))
                    assert all(after[k:k+stride] in seq for k in range(0,len(after),stride))
                rebuilt = bytearray()
                while len(rebuilt)<len(after):
                    material,points,faces,coords,sphere = split[j]
                    j += 1
                    assert material==mat
                    if sphere!=r:
                        assert np.linalg.norm(coords-sphere[:3],axis=1).max() <= sphere[3]
                    rebuilt.extend(points[faces].tobytes())
                assert rebuilt==after
            assert j==len(split)
        print(f"PASS: {removed} removed faces, {extra} splits, exact surviving faces and cell references")


if __name__=="__main__":
    synthetic()
    if len(sys.argv)>1:
        audit(*map(Path,sys.argv[1:]))
