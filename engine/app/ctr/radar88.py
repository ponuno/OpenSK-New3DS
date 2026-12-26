"""North-up 128-unit Tamriel chart from installed LAND, water and placed buildings."""
import struct,sys,re,math
from pathlib import Path
from PIL import Image,ImageDraw
import numpy as np
from magic88 import root,key

game=Path(sys.argv[1])
out=Path(sys.argv[2]) if len(sys.argv)>2 else root
out.mkdir(parents=True,exist_ok=True)
world=(game/'world_tamriel.osk').read_bytes()
meshes=(game/'meshes.osk').read_bytes()
def toc(b):
    n=struct.unpack_from('<I',b,8)[0]
    off=struct.unpack_from('<Q',b,16)[0]
    return struct.iter_unpack('<QQIIHHI',b[off:off+32*n])
names=struct.unpack_from('<Q',meshes,24)[0]
bounds={}
for k,s,_,_,kind,_,name in toc(meshes):
    if kind!=1 or name==0xffffffff: continue
    path=meshes[names+name:meshes.index(b'\0',names+name)].decode('ascii','ignore').lower()
    if re.search(r'house\d+\.nif|mill\d*\.nif|inn\d*\.nif|bridge\d*\.nif|tower\d*\.nif|stables?\d*\.nif',path):
        bounds[k]=struct.unpack_from('<6f',meshes,s+24)

H,W=3072,3840
z=np.full((H,W),np.nan,dtype='f')
sea=np.full((H,W),-1e6,dtype='f')
buildings=[]
for _,s,sz,raw,kind,_,_ in toc(world):
    if kind not in (3,4): continue
    assert sz==raw
    form,x,y=struct.unpack_from('<Ihh',world,s+(8 if kind==4 else 12))
    x=(x+56)*32
    y=(y+42)*32
    if form!=0x3c or not (0<=x<W and 0<=y<H): continue
    if kind==4:
        _,_,scale,_,_,bias=struct.unpack_from('<6f',world,s+24)
        for q in range(4):
            off=struct.unpack_from('<I',world,s+56+56*q+40)[0]
            i,j=x+16*(q%2),y+16*(q//2)
            a=np.ndarray((16,16),'<i2',world,s+off+4,(17*16,16))
            z[j:j+16,i:i+16]=a*scale+bias
    else:
        water,n,refs,nm,keys=struct.unpack_from('<f4I',world,s+44)
        if struct.unpack_from('<H',world,s+6)[0]&8 and -50000<water<50000:
            sea[y:y+32,x:x+32]=water
        models=struct.unpack_from(f'<{nm}Q',world,s+keys)
        for i in range(n):
            ref=s+refs+104*i
            k,flags=struct.unpack_from('<HH',world,ref+8)
            if k>=nm or flags&2 or models[k] not in bounds: continue
            l,b,_,r,t,_=bounds[models[k]]
            if max(r-l,t-b)>5500 or min(r-l,t-b)<250: continue
            a1,a2,_,tx,b1,b2,_,ty=struct.unpack_from('<8f',world,ref+40)
            buildings.append([((tx+a1*u+a2*v)/128+1792,(ty+b1*u+b2*v)/128+1344)
                              for u,v in [(l,b),(l,t),(r,t),(r,b)]])
valid=np.isfinite(z)
z[~valid]=0
dy,dx=np.gradient(z)
# Sun from the north-west: smooth hypsometric tint, no contour speckle.
shade=.84+.30*np.clip((dx-dy)/420,-1,1)
stops=[-300,900,2200,3600,5200,7000]
ramp=[(52,82,58),(76,103,70),(107,117,88),(135,130,108),(168,163,148),(210,212,207)]
rgb=np.empty((H,W,3),np.uint8)
for i in range(3):
    rgb[:,:,i]=np.clip(np.interp(z,stops,[c[i] for c in ramp])*shade,0,255)
water=(z<=sea)&valid
depth=np.clip((sea-z)/900,0,1)
for i,(shallow,deep) in enumerate(zip((72,126,148),(25,66,100))):
    rgb[water,i]=(shallow+(deep-shallow)*depth[water]).astype(np.uint8)
ocean=(~valid)&(sea>-50000)
rgb[ocean]=[22,56,84]
rgb[~valid&~ocean]=[13,23,29]
im=Image.fromarray(rgb)
draw=ImageDraw.Draw(im)
for poly in buildings: draw.polygon(poly,fill='#86775c',outline='#d2bc93')
rgb=np.asarray(im,dtype=np.uint16)
p=(rgb[:,:,0]>>3)<<11|(rgb[:,:,1]>>2)<<5|(rgb[:,:,2]>>3)
tiles=p.reshape(H//128,128,W//128,128).transpose(0,2,1,3)
(out/'radar88.bin').write_bytes(tiles.astype('<u2').tobytes())
print(int(valid.sum()),'LAND samples,',len(buildings),'footprints,',tiles.nbytes,'bytes')
