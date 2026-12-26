"""Recover regional biomes from the original, uncompressed CTR LAND textures."""
from pathlib import Path
import struct
import numpy as np
from PIL import Image

root=Path(__file__).resolve().parents[2]/'build/river'
src=root/'world'
registry=(src/'regions.bin').read_bytes()
rgb=np.zeros((736,936,3),dtype='u1')
count=struct.unpack_from('<I',registry,4)[0]
for i in range(count):
    name,cx,cy=struct.unpack_from('<24sii',registry,44+i*40)
    with (src/'regions'/name.rstrip(b'\0').decode()).open('rb') as f:
        head=f.read(9320)
        assert head[:4]==b'CRW0'
        blob,instances=struct.unpack_from('<II',head,2124)
        f.seek(9320+1572864+blob+instances*56)
        w,h=struct.unpack('<II',f.read(8))
        f.seek(w*h*2,1)
        # 48 RGBA4 textures. Each 64x64 output footprint contains 8x8
        # Morton tiles. Sample the same texel in each of the 64 tiles.
        tex=np.frombuffer(f.read(48*(8+256*256*2)),'<u2').reshape(48,-1)
        assert (tex[:,[0,2]]==256).all()
        px=tex[:,4:].reshape(48,4,8,4,8,64)[:,:,:,:,:,31]
        colours=np.stack([((px>>s)&15).mean(axis=(2,4))*17 for s in (12,8,4)],axis=3)
        for p in range(48):
            f.seek(struct.unpack_from('<I',head,12+p*44)[0]+12)
            index=struct.unpack('<I',f.read(4))[0]
            assert 1<=index<=48
            x=(cx+56)*8+4*(p%6)
            y=(cy+41)*8+4*(p//6)
            rgb[y:y+4,x:x+4]=colours[index-1]
Image.fromarray(rgb[::-1]).save(root/'visual29/biomes.png')
print('LAND material pages',count*48,'output',rgb.shape)
