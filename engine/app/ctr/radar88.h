#include "quest/quest.h"
#include "hud95_state.h"
static u16 *plates88;
static FILE *chart88,*plates_file88;
static int plate88_index=-1;
// A 111-pixel disc can intersect at most two tiles per axis. The low bits
// of the tile coordinates are distinct for every tile in that window.
static struct { int tag; u16 px[128*128]; } tiles88[4];
static struct {
    int cx,cy;
    bool valid,plate;
    u16 pixels[111][111];
} relief96;
static void loadplates88(void) {
    relief96.valid=false;
    chart88=fopen("sdmc:/3ds/OpenSK/radar88.bin","rb");
    for (int i=0;i<4;i++) tiles88[i].tag=-1;
    plates_file88=fopen("sdmc:/3ds/OpenSK/panels88.bin","rb");
    if (!plates_file88) return;
    /* Keep one plate, not all six: the bottom screen changes plates only
       when the player changes tabs. Linear memory leaves the small normal
       heap available for menu/SWF allocations. */
    plates88=linearAlloc(sizeof page83);
    plate88_index=-1;
}
static bool chart_disc88(void) {
    int cx=(int)floorf(scene->map_pos[0]/128)+1792;
    int cy=(int)floorf(scene->map_pos[1]/128)+1344;
    if (!chart88 || scene->map_world!=0x3c || cx<55 || cy<55 || cx>=3840-55 || cy>=3072-55) return false;
    for (int j=(cy-55)>>7;j<=(cy+55)>>7;j++) for (int i=(cx-55)>>7;i<=(cx+55)>>7;i++) {
        int tag=j*30+i;
        typeof(*tiles88) *t=&tiles88[(j&1)*2+(i&1)];
        if (t->tag==tag) continue;
        t->tag=-1;
        if (fseek(chart88,tag*sizeof t->px,SEEK_SET) || fread(t->px,sizeof t->px,1,chart88)!=1) {
            fclose(chart88); chart88=NULL;
            return false;
        }
        t->tag=tag;
    }
    for (int x=-55;x<=55;x++) for (int y=-55;y<=55;y++) {
        if (x*x+y*y>55*55) continue;
        int i=cx+x,j=cy+y;
        const u16 *tile=tiles88[((j>>7)&1)*2+((i>>7)&1)].px;
        u16 c=tile[(j&127)*128+(i&127)];
        /* Relief, roads and roofs are shaded by the converter. */
        int edge=x*x+y*y-2116;
        if (edge>0) c=blend189(c,rgb83(0x11181d),edge/64);
        page83[(160+x)*240+134+y]=c;
    }
    return true;
}
static void background88(int i) {
    if ((unsigned)i>=6) {
        rect83(0,0,320,240,ink83);
        return;
    }
    if (plates88 && i!=plate88_index) {
        if (fseek(plates_file88,(long)i*(long)sizeof page83,SEEK_SET) ||
            fread(plates88,sizeof page83,1,plates_file88)!=1) {
            linearFree(plates88); plates88=NULL;
            fclose(plates_file88); plates_file88=NULL;
            plate88_index=-1;
        } else {
            plate88_index=i;
        }
    }
    if (plates88) memcpy(page83,plates88,sizeof page83);
    else rect83(0,0,320,240,ink83);
}
// North stays up. The height field is already resident for the horizon.
// Four pixels per sample, bilinear albedo and slope shading for relief.
static void terrain88(void) {
    int cx=(int)floorf(scene->map_pos[0]/256)-4*HZ_X0;
    int cy=(int)floorf(scene->map_pos[1]/256)-4*HZ_Y0;
    /* Only the base relief is quantized to 256 world units. Restore
     * the plate outside the disc too, before drawing the current pins. */
    if (relief96.valid && relief96.cx==cx && relief96.cy==cy &&
        relief96.plate==(plates88!=NULL)) {
        for (int x=0;x<111;x++)
            memcpy(page83+(105+x)*240+79,relief96.pixels[x],sizeof relief96.pixels[x]);
        return;
    }
    for (int x=-55;x<=55;x++) for (int y=-55;y<=55;y++) {
        int rr=x*x+y*y;
        if (rr>55*55) continue;
        int i=(cx+x)>>2,j=(cy-y)>>2;
        if ((unsigned)i>=HZ_WIDTH-1 || (unsigned)j>=HZ_HEIGHT-1) continue;
        const HzPoint *p=hz_points+j*HZ_WIDTH+i;
        if (!p->valid) continue;
        int a=(cx+x)&3,b=(cy-y)&3;
        int shade=204+(p[HZ_WIDTH].z-p[1].z)/10-rr/43;
        shade=shade<90?90:shade>320?320:shade;
        unsigned col=0;
        for (int k=0;k<3;k++) {
            int top=p->rgb[k]*(4-a)+p[1].rgb[k]*a;
            int bottom=p[HZ_WIDTH].rgb[k]*(4-a)+p[HZ_WIDTH+1].rgb[k]*a;
            int v=(((4-b)*top+b*bottom)*shade>>12)+6;
            col=(col<<8)|(v>255?255:v);
        }
        page83[(160+x)*240+134-y]=rgb83(col);
    }
    for (int x=0;x<111;x++)
        memcpy(relief96.pixels[x],page83+(105+x)*240+79,sizeof relief96.pixels[x]);
    relief96.cx=cx; relief96.cy=cy;
    relief96.valid=true; relief96.plate=plates88!=NULL;
}
static int units88;
enum Pin88 { PLACE88, CUSTOM88, QUEST88, DOOR88 };
static void pin88(const float *at,u32 color,enum Pin88 kind) {
    if (!at) return;
    float dx=(at[0]-scene->map_pos[0])/units88,dy=(scene->map_pos[1]-at[1])/units88;
    float d=dx*dx+dy*dy;
    bool quest=kind==QUEST88 || kind==DOOR88;
    if (kind==PLACE88 && d>47*47) return;
    /* Keep nearby objectives clear of the player arrow. Like the compass,
       omit a coincident target: there is no direction to point to. */
    if (quest && d*units88*units88<1.f) return;
    if (d>47*47 || (quest && d<16*16)) {
        float s=(d>47*47?47.f:16.f)/sqrtf(d);
        dx*=s; dy*=s;
    }
    int x=160+roundf(dx),y=105+roundf(dy);
    if (quest) {
        /* Solid objective, hollow doorway. Draw spans into the RGB565 page. */
        for (int j=-5;j<=5;j++) {
            int r=5-abs(j);
            rect83(x-r,y+j,2*r+1,1,ink83);
            if (r) rect83(x-r+1,y+j,2*r-1,1,color);
            if (kind==DOOR88 && r>=3) rect83(x-1,y+j,3,1,ink83);
        }
        return;
    }
    int r=kind==CUSTOM88?5:3;
    for (int a=0;a<=r+1;a++) diamond83(x,y,a,a==r || a==1?color:0x101010);
}
static void draw_targets88(const OskQuestTarget *targets,u32 count) {
    /* HUD objective first in the cache, last on screen when pins overlap. */
    while (count) {
        const OskQuestTarget *t=&targets[--count];
        if (!scene->interior && t->in_player_space && t->world==scene->map_world) {
            pin88(t->pos,gold83,t->door?DOOR88:QUEST88);
            continue;
        }
        /* Indoors the chart is centred on the exit, in exterior coordinates. */
        for (int j=(int)t->nway-1;j>=0;j--) if (t->way[j].world==scene->map_world) {
            pin88(t->way[j].pos,gold83,t->way[j].door?DOOR88:QUEST88);
            break;
        }
    }
}
static void objectives88(void) {
    const OskQuestTarget *targets;
    u32 count=ctr95_radar_targets(&targets);
    draw_targets88(targets,count);
}
static void radar88(void) {
    units88=chart_disc88()?128:256;
    if (units88==256) terrain88();
    const OskUiMarker *m;
    unsigned n=osk_ui_map_markers(&m);
    for (unsigned i=0;i<n;i++) if (m[i].at.world==scene->map_world && (m[i].discovered || (m[i].at.flags&1)))
        pin88(m[i].at.pos,m[i].discovered?white83:silver83,PLACE88);
    pin88(osk_ui_map_mark(),0x76ceff,CUSTOM88);
    float angle=scene->map_heading,s=sinf(angle),c=cosf(angle);
    for (int y=-11;y<=11;y++) for (int x=-11;x<=11;x++) {
        float a=x*s-y*c,side=x*c+y*s,b=fabsf(side);
        if (a>=-b*.48f-4 && a+2.45f*b<=10)
            rect83(160+x,105+y,1,1,a<-b*.48f-2 || a+2.45f*b>6?ink83:side>0?0xc6bda8:white83);
    }
    label83(147,50,28,ink83,L93(north),true);
    label83(145,50,28,ink83,L93(north),true);
    label83(146,51,28,ink83,L93(north),true);
    label83(146,49,28,white83,L93(north),true);
    objectives88();
}
static void gauge88(int x,int y,int w,float amount,u32 color) {
    for (int j=-3;j<=3;j++) {
        int dx=abs(j);
        rect83(x+dx,y+j,w-2*dx,1,dx==3?0x858580:ink83);
        if (dx<2) rect83(x+4,y+j,(w-8)*fminf(1,fmaxf(0,amount)),1,j<0?color+0x202020:color);
    }
    diamond83(x+3,y,3,silver83); diamond83(x+w-4,y,3,silver83);
}
