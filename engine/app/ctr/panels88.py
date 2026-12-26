"""Bake native 320x240 bottom-screen backplates from the user's LE textures."""
from pathlib import Path
from magic88 import Archive, key, root, Image, ImageOps, ImageDraw, np, sys
import math
if len(sys.argv)>2 and sys.argv[2]!="--no-previews":
    root=Path(sys.argv[2])
root.mkdir(parents=True,exist_ok=True)
previews="--no-previews" not in sys.argv[2:]
archive=Archive(sys.argv[1])
def image(path):
    return archive.image(key('textures/'+path))

def bg(path,box,brightness):
    im=image(path)
    if box: im=im.crop(box)
    return np.array(ImageOps.fit(im.convert('RGB'),(320,240)),dtype=float)*brightness

sky='interface/intfullnebulapanarama.dds'
stars=bg('interface/intstarstile01.dds',None,.45)
paper=bg('clutter/quest/tgparchmentpaper.dds',(65,55,445,460),.22)
nebula=bg(sky,(0,0,660,512),.42)
yy,xx=np.indices((240,320))
def base(i):
    a=np.full((240,320,3),[7.,11.,16.])
    if i in (0,1,2,5):
        a+=nebula+stars
        if i==1: a+=bg(sky,(625,0,1290,512),.32)
    if i in (3,4):
        a+=paper*[.62,.65,.63]
    if i==4:
        a+=bg('dungeons/dwemerruins/dweobservatoryskyrimmap.dds',None,.64)*[1,.9,.68]
    mask=np.minimum(1,((xx-160)/215)**2+((yy-120)/170)**2)
    a*=1-.54*mask[:,:,None]
    if i and i<5:
        a[0:68]*=.65
        a[197:]*=.42
        if i!=4: a[70:196]*=.67
    elif not i:
        a[:24]*=.45
        a[185:]*=.45
    return Image.fromarray(np.uint8(np.clip(a,0,255)))

def plate(i):
    im=base(i)
    if i==0:
        for side,who in enumerate(('mage','warrior')):
            art=image('interface/books/constellation/the '+who+'.png')
            art=ImageOps.fit(art,(82,98))
            rgb=np.asarray(art)[:,:,:3].astype(float)
            lit=Image.fromarray(np.uint8(np.minimum(255,rgb*1.7+36)))
            im.paste(lit,(4+side*230,40),art.getchannel('A'))
    scale=4
    layer=Image.new('RGBA',(320*scale,240*scale))
    d=ImageDraw.Draw(layer)
    def line(points,color,width=1):
        d.line([(round(x*scale),round(y*scale)) for x,y in points],fill=color,width=max(1,round(width*scale)))
    def bar(y,left,right):
        for x in (left,right):
            flip=1 if x==left else -1
            line([(x+flip*8,y-4),(x,y),(x+flip*8,y+4),(x+flip*12,y),(x+flip*8,y-4)],'#a5a69d')
            line([(x+flip*3,y),(x+flip*8,y)],'#e5debd')
        line([(left+12,y),(right-12,y)],'#747d7d',.8)
    if i==0:
        bar(23,6,314)
        bar(185,6,314)
        for radius,color,width in [(61,'#05070a',7),(64,'#92948e',1),(62,'#444948',.6),(59,'#d7cdb5',1),(56,'#626360',1)]:
            d.ellipse(tuple(v*scale for v in (160-radius,105-radius,160+radius,105+radius)),outline=color,width=round(width*scale))
        for j in range(120):
            t=j*math.pi/60
            def at(r): return (160+r*math.cos(t),105+r*math.sin(t))
            line([at(56),at(61 if j%5==0 else 58)],'#e6d5aa' if j%5==0 else '#8b9090',1 if j%5==0 else .6)
        for j in range(4):
            t=j*math.pi/2
            def point(r,h): return (160+r*math.cos(t)-h*math.sin(t),105+r*math.sin(t)+h*math.cos(t))
            line([point(51,0),point(60,-4),point(66,0),point(60,4),point(51,0)],'#ead9af',1.2)
    elif i<5:
        bar(68,6,314)
        bar(197,6,314)
        for side in (0,1):
            x=5 if not side else 315
            line([(x,75),(x,190)],'#50595b',.65)
            for y in (78,187):
                dx=1 if not side else -1
                dy=1 if y==78 else -1
                line([(x,y+dy*9),(x+dx*4,y),(x+dx*13,y-dy*4)],'#8b9087',.85)
    im.paste(layer.resize(im.size,Image.Resampling.LANCZOS),(0,0),layer.getchannel('A').resize(im.size,Image.Resampling.LANCZOS))
    return im

with (root/'panels88.bin').open('wb') as f:
    for i in range(6):
        im=plate(i)
        if previews: im.save(root/f'plate{i}.png')
        a=np.array(im,dtype=np.uint16)
        p=((a[:,:,0]>>3)<<11)|((a[:,:,1]>>2)<<5)|(a[:,:,2]>>3)
        f.write(p[::-1].T.astype('<u2').tobytes())
