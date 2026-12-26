"""Bake a continuous Tamriel colour map plus repeatable short-scale detail."""
from pathlib import Path
import struct
import sys
import numpy as np
from PIL import Image

portable=len(sys.argv)==3 and sys.argv[1]=='--land-grid'
root=Path(sys.argv[2]) if portable else Path(__file__).resolve().parents[2]/'build/river'
src=root/'world27'
dst=root/'world29'
dst.mkdir(exist_ok=True)
for f in (() if portable else src.rglob('*.bin')):
    link=dst/f.relative_to(src)
    link.parent.mkdir(exist_ok=True)
    if not link.exists():
        link.hardlink_to(f)
    assert link.samefile(f)

def morton(w,h):
    y,x=np.indices((h,w))
    spread=np.array([0,1,4,5,16,17,20,21])
    return (y//8*(w//8)+x//8)*64+spread[x%8]+2*spread[y%8]

def material(file):
    w,h,fmt=struct.unpack('<III',file.read(12))
    data=np.frombuffer(file.read(w*h*2),'<u2')[morton(w,h)]
    bits=[(11,31),(5,63),(0,31)] if fmt else [(12,15),(8,15),(4,15)]
    rgb=np.stack([((data>>s)&m)*(255./m) for s,m in bits],axis=2)
    return np.asarray(Image.fromarray(rgb.astype('uint8')).resize((256,256)),dtype=float)

def write(name,rgb):
    h,w,_=rgb.shape
    rgb=np.clip(rgb,0,255)
    Image.fromarray(rgb.astype('uint8')[::-1]).save(root/(name+'.png'))
    r,g,b=np.moveaxis(np.rint(rgb*[31,63,31]/255).astype('<u2'),2,0)
    out=np.empty(w*h,dtype='<u2')
    out[morton(w,h)]=(r<<11)|(g<<5)|b
    out.tofile(dst/(name+'.bin'))
    print(name,w,h,out.nbytes)

with (root/'visual29/materials.bin').open('rb') as f:
    stone,pine,snow=[material(f) for _ in range(3)]

# Read all original 128-unit vertices, including those omitted by the far mesh.
field=np.load(root/'land-grid.npy') if portable else np.full((2945,3745),np.nan,dtype='f4')
registry=bytes(8) if portable else (src/'regions.bin').read_bytes()
for i in range(struct.unpack_from('<I',registry,4)[0]):
    name,cx,cy=struct.unpack_from('<24sii',registry,44+i*40)
    with (src/'regions'/name.rstrip(b'\0').decode()).open('rb') as f:
        head=f.read(9320)
        for p in range(48):
            x=(cx+56)*32+16*(p%6)
            y=(cy+41)*32+16*(p//6)
            f.seek(struct.unpack_from('<I',head,12+p*44)[0]+36)
            field[y:y+17,x:x+17]=np.frombuffer(f.read(289*28),'<f4').reshape(17,17,7)[:,:,2]
assert np.isfinite(field).all()
print('Full LAND samples',field.size)

# One map texel per 512 units; texel centres coincide with the LAND samples.
z=field if portable else field[::4,::4]
gy,gx=np.gradient(z/512)
slope=np.hypot(gx,gy)
sun=np.clip((.82-.45*gx+.35*gy)/np.sqrt(1+slope**2),0,1)
relief=np.zeros_like(z)
for d in (1,3,7):
    padded=np.pad(z,d,mode='edge')
    neighbours=(padded[:-2*d,d:-d]+padded[2*d:,d:-d]+padded[d:-d,:-2*d]+padded[d:-d,2*d:])*.25
    relief+=np.clip((z-neighbours)/(d*512),-.6,.6)
def unit(a):
    return np.clip(a,0,1)
def contrast(image):
    gray=image.mean(axis=2)
    return np.clip((gray-gray.mean())/max(gray.std(),1),-2.5,2.5)
def repeat(image):
    return np.tile(image,(3,4,1))[:z.shape[0],:z.shape[1]]
def blend(a,b,t):
    return a+(b-a)*t[:,:,None]
# Sample the four surrounding LAND footprints at each vertex. Their colour
# preserves roads, tundra, and low snowfields below the alpine snow line.
raw=np.asarray(Image.open(root/'visual29/biomes.png'),dtype=float)[::-1]
p=np.pad(raw,((1,1),(1,1),(0,0)),mode='edge')
land=(p[1:,1:]+p[1:,:-1]+p[:-1,1:]+p[:-1,:-1])*.25
cold=unit((land[:,:,2]-77)/62)*unit((land[:,:,2]-land[:,:,0]+12)/20)
rock=unit((slope-.16)*1.5+(z-1200)/4600)
ice=unit(np.maximum((z-3200)/1750,1.27*cold)-.61*slope+.11*contrast(repeat(snow)))
forest=repeat(pine)*.24+[22,29,18]+land*.59
cliff=repeat(stone)*.66+[39,38,38]
colour=blend(blend(forest,cliff,rock),repeat(snow)*.55+[91,99,111],ice)
shade=np.clip(.54+.56*sun+.23*relief,.30,1.27)
colour=colour*shade[:,:,None]+(1-sun[:,:,None])*[0,4,12]
write('ridge29',np.pad(colour,((0,1024-z.shape[0]),(0,1024-z.shape[1]),(0,0)),mode='edge'))
# Neutral mid-grey is unity with TEV's 2x modulation. Preserve the diffuse
# stone strata at two frequencies without tinting snow or magnifying noise.
fine=contrast(stone)
detail=128+20*fine+9*np.tile(fine[::2,::2].T,(2,2))+7*contrast(pine)
write('strata29',np.repeat(detail[:,:,None],3,axis=2))
if portable:
    # bake_ridge74.py: composite quantised RGB565 strata into the single CTR texture.
    def unpack(name, side):
        raw=np.fromfile(dst/(name+'.bin'),'<u2')[morton(side,side)]
        return np.stack([((raw>>s)&m)*(255./m) for s,m in ((11,31),(5,63),(0,31))],axis=2)
    write('ridge74',unpack('ridge29',1024)*np.tile(unpack('strata29',256),(4,4,1))/127.5)
