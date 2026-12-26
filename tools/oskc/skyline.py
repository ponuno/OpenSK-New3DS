"""Bake a Riverwood horizon from exported Tamriel LAND and tileable sky/water noise."""
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

world, out = map(Path, sys.argv[1:3])
geometry = '--terrain' in sys.argv
out.mkdir(parents=True, exist_ok=True)
rng = np.random.default_rng(25)

def noise(w,h,nx,ny):
    a = rng.standard_normal((ny,nx))
    x,y = np.meshgrid(np.arange(w)*nx/w,np.arange(h)*ny/h)
    i,j = x.astype(int),y.astype(int)
    s,t = x-i,y-j
    s,t = s*s*(3-2*s),t*t*(3-2*t)
    return ((1-t)*((1-s)*a[j,i]+s*a[j,(i+1)%nx])
            + t*((1-s)*a[(j+1)%ny,i]+s*a[(j+1)%ny,(i+1)%nx]))

def write(name, rgb):
    h,w,_ = rgb.shape
    rgb=np.clip(rgb,0,255)
    Image.fromarray(rgb.astype('uint8')).transpose(Image.Transpose.FLIP_TOP_BOTTOM).save(out/(name+'.png'))
    r,g,b = np.moveaxis(np.rint(rgb*[31,63,31]/255).astype('<u2'),2,0)
    y,x=np.indices((h,w))
    m=np.array([0,1,4,5,16,17,20,21])
    idx=(y//8*(w//8)+x//8)*64 + m[x%8]+2*m[y%8]
    packed=np.empty(w*h,dtype='<u2')
    packed[idx]=(r<<11)|(g<<5)|b
    packed.tofile(out/(name+'.bin'))

# In geometry mode collect one vertex per 1024 world units across the registry.
ox,oy=21300,-45420
field=np.full((369,469),np.nan) if geometry else np.zeros((1025,1025))
if '--land-grid' in sys.argv:
    field=np.load(world/'land-grid.npy')[::2,::2]
    assert geometry and field.shape==(369,469)
    registry=bytes(8)
else:
    registry=(world/'regions.bin').read_bytes()
for i in range(struct.unpack_from('<I',registry,4)[0]):
    name,cx,cy=struct.unpack_from('<24sii',registry,44+i*40)
    x0,y0=cx*32-ox//128+512,cy*32-oy//128+512
    if not geometry and (x0<0 or y0<0 or x0+96>1024 or y0+128>1024):
        continue
    with (world/'regions'/name.rstrip(b'\0').decode()).open('rb') as f:
        head=f.read(9320)
        for p in range(48):
            x,y=x0+16*(p%6),y0+16*(p//6)
            f.seek(struct.unpack_from('<I',head,12+p*44)[0]+36)
            grid=np.frombuffer(f.read(289*28),'<f4').reshape(17,17,7)[:,:,2]
            if geometry:
                x,y=cx*4+224+2*(p%6),cy*4+164+2*(p//6)
                field[y:y+3,x:x+3]=grid[::8,::8]
            else:
                field[y:y+17,x:x+17]=grid

w,h=1024,512
az=(np.arange(w)+.5)*2*np.pi/w
el=((np.arange(h)+.5)/h-.5)*np.pi
sun=np.maximum(0,(np.cos(el)[:,None]*(.45*np.cos(az)-.35*np.sin(az))+.82*np.sin(el)[:,None]))
t=np.clip(el[:,None]/1.3,0,1)**.68
sky=(1-t)*[199,220,236]+t*[36,93,159]
rgb=sky[:,None,:]+sun[:,:,None]**18*[67,53,31]
cloud=sum(noise(w,h,12<<i,18<<i)*.56**i for i in range(6))
alpha=np.clip((cloud+.18)*.68,0,1)*np.clip(el[:,None]*5,0,1)*np.clip((1.5-el[:,None])*4,0,1)
rgb=rgb*(1-alpha[:,:,None])+alpha[:,:,None]*(np.clip(219+cloud*13,185,253)[:,:,None]+[0,3,6])
if geometry:
    # Only clouds stay on the dome. The ridges use world-space vertices.
    write('clouds26',rgb)
    valid=np.isfinite(field)
    field=np.nan_to_num(field)
    gy,gx=np.gradient(field/1024)
    slope=np.hypot(gx,gy)
    lit=np.clip((.82-.45*gx+.35*gy)/np.sqrt(1+slope**2),0,1)
    snow=np.clip((field-3500)/2400-slope*.39,0,1)
    rock=np.clip(slope*.9+(field-800)/4000,0,1)
    base=np.array([45,68,54])+rock[:,:,None]*[31,11,30]
    colour=(base+snow[:,:,None]*[132,133,132])*(.53+.60*lit[:,:,None])
    points=np.zeros(field.shape,dtype=[('z','<i2'),('rgb','u1',3),('valid','u1')])
    points['valid']=valid
    points['z']=np.rint(field*.5)
    points['rgb']=np.clip(colour,0,255)
    points.tofile(out/'height26.bin')
    print('LAND vertices',valid.sum(),'/',field.size,'height range',field.min(),field.max(),'bytes',points.nbytes)
    if '--land-grid' in sys.argv:
        waves=sum(noise(128,128,4<<i,12<<i)*.55**i for i in range(4))
        glint=np.clip((waves-1.25)*.8,0,1)
        water=np.clip(182+waves*26+glint*42,85,255)
        write('water25',np.stack([water,water,water],axis=-1))
    sys.exit(0)
gy,gx=np.gradient(field/128)
for d in range(350,31,-1):
    u=512+d*np.cos(az)
    v=512+d*np.sin(az)
    i,j=u.astype(int),v.astype(int)
    a,b=u-i,v-j
    z=(1-b)*((1-a)*field[j,i]+a*field[j,i+1])+b*((1-a)*field[j+1,i]+a*field[j+1,i+1])
    top=np.arctan2(z+35,d*128)
    slope=np.hypot(gx[j,i],gy[j,i])
    lit=np.clip((.82-.45*gx[j,i]+.35*gy[j,i])/np.sqrt(1+slope**2),0,1)
    snow=np.clip((z-3600)/2000-slope*.44,0,1)
    colour=(np.array([49,76,88])+lit[:,None]*[52,48,42])+snow[:,None]*[116,108,102]
    mist=.32+.60*d/350
    colour=colour*(1-mist)+np.array([183,208,231])*mist
    rows,cols=np.where((el[:,None]<=top)&(el[:,None]>-.19))
    rgb[rows,cols]=colour[cols]
fade=np.clip((.025-el[:,None,None])/.20,0,1)
rgb=rgb*(1-fade)+np.array([170,195,216])*fade
write('sky25',rgb)

# Scrolling highlights: continuous noise on both axes at the tile boundaries.
waves=sum(noise(128,128,4<<i,12<<i)*.55**i for i in range(4))
glint=np.clip((waves-1.25)*.8,0,1)
water=np.clip(182+waves*26+glint*42,85,255)
write('water25',np.stack([water,water,water],axis=-1))
