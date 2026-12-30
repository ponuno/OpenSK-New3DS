"""North-up 128-unit Tamriel chart from installed LAND, water and placed buildings."""
import struct,sys,re,math
from pathlib import Path
from PIL import Image,ImageDraw,ImageFilter
import numpy as np
from magic88 import root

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
roads={}
trees=set()
bridges=set()
for k,s,_,_,kind,_,name in toc(meshes):
    if kind!=1 or name==0xffffffff: continue
    path=meshes[names+name:meshes.index(b'\0',names+name)].decode('ascii','ignore').lower()
    path=re.sub(r'@[0-9a-f]+\.nif$', '.nif',path)
    if '/landscape/roads/road' in path:
        # Sample the actual paving stones: straight bounding boxes would
        # paint over the insides of curves and the gaps at junctions.
        n,stride=struct.unpack_from('<I8xH',meshes,s+8)
        offset=struct.unpack_from('<I',meshes,s+96)[0]
        scale=struct.unpack_from('<6f',meshes,s+64)
        xyz=np.ndarray((n,3),'<i2',meshes,s+offset,(stride,2))
        roads[k]=xyz*np.array(scale[:3])+scale[3:]
        del xyz  # release the view into the mesh archive
    elif '/trees/tree' in path and not re.search('stump|cut|log|hollow|fallen|dead|branch',path):
        trees.add(k)
        bounds[k]=struct.unpack_from('<6f',meshes,s+24)
    elif re.search(r'(house\d+|mill\d*|inn\d*|bridge\d*|tower\d*|stables?\d*)\.nif$',path):
        if 'bridge' in path: bridges.add(k)
        bounds[k]=struct.unpack_from('<6f',meshes,s+24)
del meshes

H,W=3072,3840
z=np.full((H,W),np.nan,dtype='f')
sea=np.full((H,W),-1e6,dtype='f')
buildings=[]
forest=[]
paving=np.zeros((H*2,W*2),np.uint8)
segments=0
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
            if k>=nm or flags&2: continue
            model=models[k]
            if model in roads:
                mat=np.array(struct.unpack_from('<8f',world,ref+40)).reshape(2,4)
                xy=np.rint((roads[model]@mat[:,:3].T+mat[:,3])/64+[3584,2688]).astype(np.int32)
                u,v=xy.T
                ok=(u>=0)&(u<W*2)&(v>=0)&(v<H*2)
                paving[v[ok],u[ok]]=255
                segments+=1
                continue
            if model not in bounds: continue
            l,b,low,r,t,high=bounds[model]
            a1,a2,_,tx,b1,b2,_,ty=struct.unpack_from('<8f',world,ref+40)
            if model in trees:
                if high-low>600:
                    radius=max(1.3,min(3.1,(r-l+t-b)*math.hypot(a1,b1)/800))
                    forest.append((tx/128+1792,ty/128+1344,radius))
                continue
            if max(r-l,t-b)>5500 or min(r-l,t-b)<250: continue
            corners=[((tx+a1*u+a2*v)/128+1792,(ty+b1*u+b2*v)/128+1344)
                     for u,v in [(l,b),(l,t),(r,t),(r,b)]]
            if r-l>t-b: corners=corners[1:]+corners[:1]
            buildings.append((corners,model in bridges))
del world,roads
valid=np.isfinite(z)
z[~valid]=0
dy,dx=np.gradient(z)
# Sun from the north-west: smooth hypsometric tint, no contour speckle.
shade=.93+.42*np.clip((dx-dy)/320,-1,1)
stops=[-300,900,2200,3600,5200,7000]
ramp=[(97,108,93),(110,121,103),(129,135,118),(143,147,142),(176,185,188),(229,235,237)]
rgb=np.empty((H,W,3),np.uint8)
for i in range(3):
    rgb[:,:,i]=np.clip(np.interp(z,stops,[c[i] for c in ramp])*shade,0,255)
water=(z<=sea)&valid
depth=np.clip((sea-z)/900,0,1)
for i,(shallow,deep) in enumerate(zip((54,91,114),(22,49,69))):
    rgb[water,i]=(shallow+(deep-shallow)*depth[water]).astype(np.uint8)
ocean=(~valid)&(sea>-50000)
rgb[ocean]=[22,56,84]
rgb[~valid&~ocean]=[13,23,29]
bank=np.asarray(Image.fromarray(water.astype('uint8')).filter(ImageFilter.MaxFilter(3)))
rgb[(bank!=0)&~water&valid]=[164,164,143]
del z,sea,dx,dy,shade,depth,bank,ocean
# Supersample symbols before splitting into tiles so borders remain seamless.
im=Image.fromarray(rgb).resize((W*2,H*2),Image.Resampling.BICUBIC)
draw=ImageDraw.Draw(im)
for x,y,radius in sorted(forest,key=lambda p:-p[1]):
    x,y,r=round(x*2),round(y*2),round(radius*2)
    for i,j,size,color in [(2,-2,r,'#41493f'),(0,0,r,'#172a2c'),(-1,1,r-1,'#2c4443'),(-1,2,1,'#758783')]:
        draw.ellipse((x+i-size,y+j-size,x+i+size,y+j+size),fill=color)
paving[water.repeat(2,axis=0).repeat(2,axis=1)]=0
coverage=Image.fromarray(paving).filter(ImageFilter.GaussianBlur(1.25)).filter(ImageFilter.MinFilter(3))
for threshold,color in [(32,'#534f44'),(81,'#b7b29f'),(155,'#ded8c4')]:
    mask=coverage.point(lambda a:max(0,min(255,(a-threshold)*10)))
    im.paste(color,(0,0,W*2,H*2),mask)
del paving,coverage,mask
for corners,bridge in buildings:
    poly=[(round(x*2),round(y*2)) for x,y in corners]
    a,b,c,d=poly
    def mid(p,q): return ((p[0]+q[0])//2,(p[1]+q[1])//2)
    u,v=mid(a,d),mid(b,c)
    draw.polygon([(x+3,y-3) for x,y in poly],fill='#363833')
    draw.polygon(poly,fill='#80664e')
    if bridge:
        for i in range(0,round(math.dist(a,b)),3):
            f=i/max(1,math.dist(a,b))
            draw.line([(round(x+(X-x)*f),round(y+(Y-y)*f)) for (x,y),(X,Y) in [(a,b),(d,c)]],
                      fill='#dfc296',width=2)
        draw.line([a,b],fill='#302822',width=2)
        draw.line([c,d],fill='#302822',width=2)
    else:
        light=(a,b) if a[1]-a[0]>d[1]-d[0] else (d,c)
        draw.polygon([*light,v,u],fill='#ceb797')
        length=math.dist(a,b)
        for i in range(3,round(length),4):
            f=i/length
            draw.line([(round(x+(X-x)*f),round(y+(Y-y)*f)) for (x,y),(X,Y) in [(a,b),(d,c)]],
                      fill='#937959')
        draw.line([u,v],fill='#fff0cc',width=2)
        draw.line(poly+[a],fill='#30261e',width=2)
im=im.resize((W,H),Image.Resampling.LANCZOS)
print(len(forest),'trees,',segments,'road sections')
rgb=np.asarray(im,dtype=np.uint16)
p=(rgb[:,:,0]>>3)<<11|(rgb[:,:,1]>>2)<<5|(rgb[:,:,2]>>3)
tiles=p.reshape(H//128,128,W//128,128).transpose(0,2,1,3)
(out/'radar88.bin').write_bytes(tiles.astype('<u2').tobytes())
print(int(valid.sum()),'LAND samples,',len(buildings),'footprints,',tiles.nbytes,'bytes')
