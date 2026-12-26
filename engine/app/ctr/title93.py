"""Bake the LE startmenu and journal artwork for the two CTR framebuffers.

Use osk-hud bake-menus <Skyrim/Data> build/ctr93/title-menus.osk --lang Russian
and title_dragon93.py first. Only the local installation supplies the artwork.
"""
from pathlib import Path
import struct
import sys
from PIL import Image

out = Path(sys.argv[2]) if len(sys.argv)>2 else Path("build/ctr93")
data = Path(sys.argv[1] if len(sys.argv)>1 else out/"title-menus.osk").read_bytes()
assert data[:4] == b"OSKU"
ns,nf,_,images,sprites,fonts,glyphs = struct.unpack_from("<HH5I",data,8)

def atlas(i):
    w,h,fmt,off,n = struct.unpack_from("<HHBxxxII",data,images+16*i)
    return Image.frombytes(("RGBA","L")[fmt],(w,h),data[off:off+n])

art = {}
anchors = {}
for i in range(ns):
    name,j,x,y,w,h = struct.unpack_from("<32sHxx4H",data,sprites+76*i)
    name=name.rstrip(b"\0").decode()
    anchors[name]=struct.unpack_from("<8f",data,sprites+76*i+44)
    if w and h:
        art[name] = atlas(j).crop((x,y,x+w,y+h))

for i in range(nf):
    name,size,j,first,count = struct.unpack_from("<32sHHII",data,fonts+56*i)
    if name.rstrip(b"\0")==b"$EverywhereFont" and size==20:
        break
else:
    raise ValueError("Missing Skyrim title font")
font=atlas(j)
chars={}
for i in range(first,first+count):
    code,x,y,w,h,dx,dy,advance=struct.unpack_from("<3H2B2bH",data,glyphs+12*i)
    chars[chr(code)]=(font.crop((x,y,x+w,y+h)),dx,dy,advance/16)

def text(dst,s,x,y,alpha=255,center=False,spacing=.6):
    width=sum(chars[c][3] for c in s)+spacing*(len(s)-1)
    x-=width/2 if center else width
    for c in s:
        mask,dx,dy,step=chars[c]
        dst.paste((alpha,)*3,(round(x)+dx,y+dy,round(x)+dx+mask.width,y+dy+mask.height),mask)
        x+=step+spacing

def sprite(dst,name,x,y,w,h):
    src=art[name].resize((w,h),Image.Resampling.LANCZOS)
    dst.paste(src,(x,y),src)

language=sys.argv[3] if len(sys.argv)>3 else "Russian"
menus={
    "Russian": ("ПРОДОЛЖИТЬ","НОВАЯ ИГРА","НАСТРОЙКИ","УПРАВЛЕНИЕ","ВЫХОД","ЗАГРУЗКА"),
    "English": ("CONTINUE","NEW GAME","SETTINGS","CONTROLS","QUIT","LOADING"),
    "German": ("FORTSETZEN","NEUES SPIEL","OPTIONEN","STEUERUNG","BEENDEN","LADEN"),
    "French": ("CONTINUER","NOUVELLE PARTIE","OPTIONS","COMMANDES","QUITTER","CHARGEMENT"),
    "Italian": ("CONTINUA","NUOVA PARTITA","OPZIONI","COMANDI","ESCI","CARICAMENTO"),
    "Spanish": ("CONTINUAR","NUEVA PARTIDA","OPCIONES","CONTROLES","SALIR","CARGANDO"),
    "Polish": ("KONTYNUUJ","NOWA GRA","OPCJE","STEROWANIE","WYJDŹ","WCZYTYWANIE"),
    "Czech": ("POKRAČOVAT","NOVÁ HRA","NASTAVENÍ","OVLÁDÁNÍ","KONEC","NAČÍTÁNÍ"),
}
*labels,loading=menus.get(language,menus["English"])
if not all(c in chars for c in "".join(labels)+loading):
    *labels,loading=menus["English"]
dragon=Image.open(out/"dragon93.png").convert("RGBA")
dragon=dragon.crop(dragon.getchannel("A").getbbox())
dragon=dragon.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
dragon.thumbnail((186,194),Image.Resampling.LANCZOS)
with (out/"title93.bin").open("wb") as file:
    file.write(b"LE93")
    for selected in range(6):
        top=Image.new("RGB",(400,240))
        top.paste(dragon,(174-dragon.width//2,120-dragon.height//2),dragon)
        sprite(top,"title_logo",5,206,60,29)
        bottom=Image.new("RGB",(320,240))
        if selected<5:
            # MainListHolder: stationary arrow, selected entry is always Entry5.
            ax,ay=anchors["title_arrow"][:2]
            sx,sy=400/960,240/544
            arrow_x,arrow_y=round(ax*sx)-5,round((ay+13)*sy)-31
            sprite(top,"title_arrow",arrow_x,arrow_y-8,16,17)
            sprite(bottom,"sys_chrome",6,6,308,228)
            text(bottom,"SKYRIM",160,23,center=True)
            for i,label in enumerate(labels):
                a=255 if i==selected else round(255*(.6-.04*abs(i-selected)))
                row=anchors[f"text_title_{5+i-selected}"]
                active=anchors["text_title_5"]
                # Preserve the movie's row centres and tracking, increasing
                # vertical spacing relative to the 240px panel for readability.
                offset=round(row[1]+row[5]/2-active[1]-active[5]/2)
                text(top,label,arrow_x-5,arrow_y+6+offset,a,spacing=row[3])
                y=(50,86,122,158,194)[i]
                text(bottom,label,160,y+6,255 if i==selected else 162,True)
                if i==selected:
                    end=160+sum(chars[c][3]+.6 for c in label)/2
                    sprite(bottom,"title_arrow",max(240,round(end)+4),y-8,16,17)
        else:
            text(top,loading,371,159)
        top.save(out/f"title93-{selected}.png")
        bottom.save(out/f"touch93-{selected}.png")
        file.write(top.transpose(Image.Transpose.ROTATE_270).tobytes("raw","BGR"))
        if selected<5:
            pixels=bottom.transpose(Image.Transpose.ROTATE_270)
            for r,g,b in struct.iter_unpack("BBB",pixels.tobytes()):
                file.write(struct.pack("<H",(r>>3)<<11|(g>>2)<<5|(b>>3)))
