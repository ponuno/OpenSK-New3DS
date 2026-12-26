#include "quest/quest.h"
static u16 *plates88;
static FILE *chart88;
// A 111-pixel disc can intersect at most two tiles per axis. The low bits
// of the tile coordinates are distinct for every tile in that window.
static struct { int tag; u16 px[128*128]; } tiles88[4];
static void loadplates88(void) {
    chart88=fopen("sdmc:/3ds/OpenSK58/radar88.bin","rb");
    for (int i=0;i<4;i++) tiles88[i].tag=-1;
    FILE *f=fopen("sdmc:/3ds/OpenSK58/panels88.bin","rb");
    if (!f) return;
    plates88=malloc(6*sizeof page83);
    if (plates88 && fread(plates88,sizeof page83,6,f)!=6) {
        free(plates88);
        plates88=NULL;
    }
    fclose(f);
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
        page83[(160+x)*240+134+y]=tile[(j&127)*128+(i&127)];
    }
    return true;
}
static void background88(int i) {
    if (plates88) memcpy(page83,plates88+i*320*240,sizeof page83);
    else rect83(0,0,320,240,ink83);
}
// North stays up. The height field is already resident for the horizon.
// Four pixels per sample, bilinear albedo and slope shading for relief.
static void terrain88(void) {
    int cx=(int)floorf(scene->map_pos[0]/256)-4*HZ_X0;
    int cy=(int)floorf(scene->map_pos[1]/256)-4*HZ_Y0;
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
}
static int units88;
static void pin88(const float *at,u32 color,bool edge) {
    if (!at) return;
    float dx=(at[0]-scene->map_pos[0])/units88,dy=(scene->map_pos[1]-at[1])/units88;
    float d=dx*dx+dy*dy;
    if (d>47*47) {
        if (!edge) return;
        float s=47/sqrtf(d);
        dx*=s; dy*=s;
    }
    int x=160+roundf(dx),y=105+roundf(dy);
    int r=edge?5:3;
    for (int a=0;a<=r+1;a++) diamond83(x,y,a,a==r || a==1?color:0x101010);
}
static void radar88(void) {
    units88=chart_disc88()?128:256;
    if (units88==256) terrain88();
    const OskUiMarker *m;
    unsigned n=osk_ui_map_markers(&m);
    for (unsigned i=0;i<n;i++) if (m[i].at.world==scene->map_world && (m[i].discovered || (m[i].at.flags&1)))
        pin88(m[i].at.pos,m[i].discovered?white83:silver83,false);
    pin88(osk_ui_map_mark(),0x76ceff,true);
    OskQuestTarget t[8];
    OskQuestSys *qs=osk_quest_app_sys();
    n=qs?osk_quest_active_targets(qs,t,8):0;
    for (unsigned i=0;i<n;i++) {
        if (!scene->interior && t[i].in_player_space) pin88(t[i].pos,gold83,true);
        else for (int j=t[i].nway-1;j>=0;j--) if (t[i].way[j].world==scene->map_world) {
            pin88(t[i].way[j].pos,gold83,true); break;
        }
    }
    float angle=scene->map_heading,s=sinf(angle),c=cosf(angle);
    for (int y=-11;y<=11;y++) for (int x=-11;x<=11;x++) {
        float a=x*s-y*c,b=fabsf(x*c+y*s);
        if (a>=b*.55f-5 && a+2.35f*b<=11)
            rect83(160+x,105+y,1,1,a<b*.55f-3 || a+2.35f*b>8?ink83:white83);
    }
    label83(147,50,28,ink83,L93(north),true);
    label83(145,50,28,ink83,L93(north),true);
    label83(146,51,28,ink83,L93(north),true);
    label83(146,49,28,white83,L93(north),true);
}
static void gauge88(int x,int y,int w,float amount,u32 color) {
    for (int j=-3;j<=3;j++) {
        int dx=abs(j);
        rect83(x+dx,y+j,w-2*dx,1,dx==3?0x858580:ink83);
        if (dx<2) rect83(x+4,y+j,(w-8)*fminf(1,fmaxf(0,amount)),1,j<0?color+0x202020:color);
    }
    diamond83(x+3,y,3,silver83); diamond83(x+w-4,y,3,silver83);
}
