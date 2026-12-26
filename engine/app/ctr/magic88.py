"""Bake LE menu materials for PICA's single diffuse stage. Run after magic88.sh."""
from pathlib import Path
import io, struct, sys, zlib
from PIL import Image, ImageOps, ImageDraw
import numpy as np

root=Path('build/magic88')
def key(s):
    h=0xcbf29ce484222325
    for c in s.encode('ascii'):
        h=((h^c)*0x100000001b3)&0xffffffffffffffff
    return h&0x7fffffffffffffff

class Archive:
    def __init__(self,path):
        f=self.f=open(path,'rb')
        magic,version,start,flags,nd,nf,_,ns,_=struct.unpack('<9I',f.read(36))
        assert magic==0x00415342 and version==104 and flags&3==3
        self.flags=flags
        f.seek(start)
        counts=[struct.unpack('<QII',f.read(16))[1] for _ in range(nd)]
        entries=[]
        for n in counts:
            folder=f.read(f.read(1)[0])[:-1]
            for _ in range(n):
                _,size,offset=struct.unpack('<QII',f.read(16))
                entries.append((folder,size,offset))
        names=f.read(ns).split(b'\0')
        assert len(entries)==nf
        self.index={}
        for name,(folder,size,off) in zip(names,entries):
            path=(folder+b'/'+name).lower().replace(b'\\',b'/')
            if path.isascii(): self.index[key(path.decode())]=(path.decode(),size,off)
    def image(self,k):
        path,size,off=self.index[k]
        self.f.seek(off)
        b=self.f.read(size&0x3fffffff)
        if self.flags&256: b=b[1+b[0]:]
        if bool(self.flags&4)!=bool(size&0x40000000): b=zlib.decompress(b[4:])
        try: return Image.open(io.BytesIO(b)).convert('RGBA')
        except Exception as e: raise RuntimeError(path) from e

def materials(pak):
    b=pak.read_bytes()
    toc=struct.unpack_from('<Q',b,16)[0]
    for i in range(struct.unpack_from('<I',b,8)[0]):
        base=struct.unpack_from('<Q',b,toc+i*32+8)[0]
        if b[base:base+4]==b'OSKM':
            n=struct.unpack_from('<H',b,base+18)[0]
            off=struct.unpack_from('<I',b,base+92)[0]
        else:
            assert b[base:base+4]==b'OSPS'
            n,off=struct.unpack_from('<II',b,base+32)
        assert n<512 and base+off+112*n<=len(b)
        for j in range(n):
            p=base+off+j*112
            tex,_,_,_,pal,flags=struct.unpack_from('<5QI',b,p)
            if not tex: continue
            row=struct.unpack_from('<f',b,p+64)[0]
            yield tex,pal if flags&0x600000 else 0,flags&0x600000,row

def texture(im,pal,flags,row,limit=128):
    # Bake the dependent texture reads of inc_effect_frag.cg. The changing
    # vertex alpha and particle lifetime are still applied at draw time.
    im.thumbnail((limit,limit),Image.Resampling.LANCZOS)
    w,h=[max(8,1<<(n-1).bit_length()) for n in im.size]
    a=np.array(im.resize((w,h)),dtype=np.uint16)
    if pal:
        lut=np.asarray(pal.resize((256,256)))
        if flags&0x200000:
            a[:,:,:3]=lut[min(255,max(0,round(row*255))),a[:,:,1],:3]
        if flags&0x400000:
            a[:,:,3]=lut[240,a[:,:,3],3]
    p=(a[:,:,0]>>4)<<12|(a[:,:,1]>>4)<<8|(a[:,:,2]>>4)<<4|(a[:,:,3]>>4)
    spread=np.array([0,1,4,5,16,17,20,21])
    y,x=np.indices((h,w))
    order=(y//8*(w//8)+x//8)*64+spread[x%8]+2*spread[y%8]
    out=np.empty(w*h,'<u2')
    out[order]=p
    return w,h,out.tobytes()

def bake(archive):
    records={}
    for pak in ['menu_meshes.osk','menu_particles.osk']:
        for tex,pal,flags,row in materials(root/pak):
            slot=(tex,pal,flags,int(min(255,max(0,row*255))) if pal else 0)
            if slot in records: continue
            # The flame flipbook is 8x4. Bias the PArray's .15 red for
            # 4-bit quantization; the material's 1.0 selects a blue row.
            fire=tex==key('textures/effects/fxfireanim04loop.dds')
            records[slot]=texture(archive.image(tex),archive.image(pal) if pal else None,
                                  flags,.29 if fire else row,256 if fire else 128)
    with (root/'magic88.bin').open('wb') as f:
        f.write(struct.pack('<I',len(records)))
        for (tex,pal,flags,row),(w,h,b) in records.items():
            f.write(struct.pack('<QQIIHH',tex,pal,flags,row,w,h))
            f.write(b)
    print(len(records),'material pages')

if __name__=='__main__':
    if len(sys.argv)>2:
        root=Path(sys.argv[2])
        root.mkdir(parents=True,exist_ok=True)
    archive=Archive(sys.argv[1])
    bake(archive)
