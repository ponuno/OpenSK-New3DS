"""Prepare PICA variable primitives from the near FaceGen batches in actors31.bin."""
import math
import zlib
import struct
import sys
from pathlib import Path
from collections import defaultdict

def patches(tris, size):
    rings = [set() for _ in range(size)]
    opposite = defaultdict(list)
    for tri in tris:
        for a,b,c in rotations(tri):
            rings[a].update((b,c))
            opposite[min(a,b),max(a,b)].append(c)
    pinned = {v for edge,adj in opposite.items() if len(adj)!=2 for v in edge}
    for i,ring in enumerate(rings):
        n = len(ring)
        if i in pinned or not 3 <= n <= 8:
            yield struct.pack('<ff',0,0)
        else:
            # Catmull-Clark on triangular faces, and original Loop beta.
            yield struct.pack('<ff',5/(3*n*n),(.625-(.375+.25*math.cos(2*math.pi/n))**2)/n)
    for tri in tris:
        indices = [33,*tri]
        for a,b,c in rotations(tri):
            adj = opposite[min(a,b),max(a,b)]
            indices.extend(adj if len(adj)==2 else (a,b))
        for a in tri:
            ring = sorted(rings[a])[:8]
            indices.extend(ring+[a]*(8-len(ring)))
        yield struct.pack('<34H',*indices)

def rotations(t):
    for k in range(3):
        yield t[k:]+t[:k]

def models(data,out):
    out.write(b'P32B')
    p = struct.unpack_from('<I',data,12)[0]
    for model in range(9):
        batches,palette,n,count = struct.unpack_from('<4I',data,p)
        p += 40 + palette*52
        vb = p + batches*20
        uv = vb + n*24
        ib = uv + n*8
        found = []
        for i in range(batches):
            base,size,start,num,tex,cut = struct.unpack_from('<4IHH',data,p+i*20)
            pos = [struct.unpack_from('<3f',data,vb+24*j) for j in range(base,base+size)]
            if cut==0 and min(x[2] for x in pos)>105 and max(x[2] for x in pos)>129:
                found.append((i,size,num,start,pos))
        (i,size,num,start,pos), = found
        raw = data[ib+2*start:ib+2*(start+num)]
        tris = list(struct.iter_unpack('<3H',raw))
        # Keep scalp, neck and dense lip/eye interiors on the base path.
        def score(t):
            x,y,z = [sum(pos[j][k] for j in t)/3 for k in range(3)]
            if y<0 or z<114 or z>129: return -1
            return (abs(x) + .4*y - .25*abs(z-121) +
                    max(math.dist(pos[a],pos[b]) for a,b,_ in rotations(t)) +
                    (4 if y>8.5 and z>120 else 0))
        ranked=sorted(tris,key=score,reverse=True)
        selected=[t for t in ranked if score(t)>0][:720] if '--full' not in sys.argv else ranked
        rest=ranked[len(selected):]
        print('Face',model,'refined',len(selected),'base',len(rest))
        out.write(struct.pack('<5I',i,size,num,len(selected),zlib.crc32(raw)))
        out.writelines(patches(selected,size))
        out.writelines(struct.pack('<3H',*t) for t in rest)
        p = (ib+count*2+15)&~15

if __name__ == '__main__':
    with Path(sys.argv[2]).open('wb') as out:
        models(Path(sys.argv[1]).read_bytes()[12:],out)
