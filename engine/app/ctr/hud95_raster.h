/* One small tiled atlas. Coordinates below are logical top-screen pixels;
 * the same quads work on the 400 and 800 targets after the scene blit. */
typedef struct {
    char magic[4];
    u16 compass[18][200], empty[10][160], full[10][160];
    u16 eye[9][20][44], marker[3][16][10];
} Hud95Art;
static Hud95Art *hud95_art;
static u16 *hud95_pixels;
static void hud95_quad(int u,int v,int w,int h,float x,float y,float width,float height,float alpha);

static void hud95_px(int x,int y,u16 c) {
    if ((unsigned)x<256 && (unsigned)y<128 && (c&15))
        hud95_pixels[tile84(x,y,256)]=c;
}
static void hud95_box(int x,int y,int w,int h,u16 c) {
    for (int j=0;j<h;j++) for (int i=0;i<w;i++) hud95_px(x+i,y+j,c);
}
static void hud95_sprite(int x,int y,int w,int h,const u16 *p) {
    for (int j=0;j<h;j++) for (int i=0;i<w;i++) hud95_px(x+i,y+j,*p++);
}
static int hud95_text(const char *s,int cx,int y,int limit,u16 color) {
    int glyph[96],n=0,w=0;
    while (*s && n<95) {
        int c=glyph83(&s);
        if (c<32) c=' ';
        if (w+g_font_adv[c]>limit) {
            while (n && w+g_font_adv[133]>limit) w-=g_font_adv[glyph[--n]];
            glyph[n++]=133;
            w+=g_font_adv[133];
            break;
        }
        glyph[n++]=c;
        w+=g_font_adv[c];
    }
    for (int shadow=1;shadow>=0;shadow--) {
        int x=cx-w/2+shadow;
        for (int g=0;g<n;g++) {
            int c=glyph[g];
            for (int j=0;j<16-shadow;j++) for (int i=0;i<16;i++) {
                int k=((c>>4)*16+j)*256+(c&15)*16+i;
                int a=(g_font_4bpp[k/2]>>(k&1?0:4))&15;
                if (a) hud95_px(x+i,y+j+shadow,(shadow?0:color)|a);
            }
            x+=g_font_adv[c];
        }
    }
    return w;
}
static void hud95_pin(int x,int y,int kind) {
    if (kind==OSK_HUD_MARK_ENEMY || kind==OSK_HUD_MARK_LOCATION) {
        for (int i=-3;i<=3;i++) {
            int r=3-abs(i);
            hud95_box(x-r-1,y+i+8,2*r+3,2,0x000f);
            hud95_box(x-r,y+i+8,2*r+1,1,kind==OSK_HUD_MARK_ENEMY?0xf33f:0xcccf);
        }
        return;
    }
    int k=kind==OSK_HUD_MARK_DOOR?1:kind==OSK_HUD_MARK_PLAYERSET?2:0;
    if (hud95_art) hud95_sprite(x-5,y,10,16,&hud95_art->marker[k][0][0]);
    else for (int j=0;j<14;j++) {
        int r=j<9?4-abs(j-4):(14-j)/2;
        hud95_box(x-r-1,y+j,2*r+3,2,0x000e);
        hud95_box(x-r,y+j,2*r+1,1,k==2?0x6dff:0xffef);
        if (k==1 && r>=2) hud95_box(x-1,y+j,3,1,0x222f);
    }
}
static void hud95_compass(const Hud95 *s) {
    static const char *const dir[][4]={
        {"С","В","Ю","З"},{"N","E","S","W"},{"N","O","S","W"},{"N","E","S","O"},
        {"N","E","S","O"},{"N","E","S","O"},{"N","E","S","W"},{"S","V","J","Z"}
    };
    if (hud95_art) hud95_sprite(28,1,200,18,&hud95_art->compass[0][0]);
    else {
        hud95_box(33,2,190,16,0x111a);
        for (int j=0;j<2;j++) hud95_box(33,2+15*j,190,1,0xddcb);
        for (int j=-7;j<=7;j++) {
            hud95_px(26+abs(j),10+j,0xffef);
            hud95_px(230-abs(j),10+j,0xffef);
        }
    }
    float yaw=remainderf(s->yaw,6.2831853f);
    for (int i=-18;i<=18;i++) {
        int x=128+(int)roundf((i*.26179939f-yaw)*94.f);
        if (x<42 || x>214) continue;
        if (i%6==0) hud95_text(dir[language93][(i/6+4)%4],x,2,16,0xfff0);
        else hud95_box(x,i%3?12:9,1,i%3?3:6,0xdddc);
    }
    for (int pass=0;pass<2;pass++) for (u32 i=0;i<s->marker_n && i<OSK_HUD_MAX_MARKERS;i++) {
        const OskHudMarker *m=s->markers+i;
        int quest=m->kind==OSK_HUD_MARK_QUEST || m->kind==OSK_HUD_MARK_DOOR;
        if (quest!=pass) continue;
        int dx=(int)roundf(remainderf(m->bearing-yaw,6.2831853f)*94.f);
        if (!quest && abs(dx)>87) continue;
        hud95_pin(128+(dx<-87?-87:dx>87?87:dx),2,m->kind);
    }
    for (int i=0;i<4;i++) hud95_box(125+i,i,7-i*2,1,0xffef);
    if (s->shout<1 || s->warning>0) {
        hud95_box(68,18,120,2,0x111c);
        hud95_box(68,18,(int)(120*s->shout),2,s->warning>0?0xf63f:0x9dff);
    }
}
static void hud95_enemy(const Hud95 *s) {
    int half=(int)roundf(70*fminf(1,fmaxf(0,s->hp)));
    if (hud95_art) {
        hud95_sprite(48,20,160,10,&hud95_art->empty[0][0]);
        for (int j=0;j<10;j++) for (int i=80-half;i<80+half;i++)
            hud95_px(48+i,20+j,hud95_art->full[j][i]);
    } else {
        hud95_box(55,21,146,8,0xddcf);
        hud95_box(56,22,144,6,0x111f);
        hud95_box(128-half,23,2*half,4,0xa11f);
        hud95_box(128-half,23,2*half,1,0xe54f);
        for (int i=-4;i<=4;i++) {
            hud95_px(50+abs(i),25+i,0xffef);
            hud95_px(206-abs(i),25+i,0xffef);
        }
    }
    hud95_text(s->name,128,30,200,0xfff0);
}
static void hud95_eye(const Hud95 *s) {
    int stage=(int)roundf(8*fmaxf(0,fminf(1,s->detection)));
    if (hud95_art) hud95_sprite(0,46,44,20,&hud95_art->eye[stage][0][0]);
    else for (int i=-21;i<=21;i++) {
        int h=stage*(441-i*i)/441;
        hud95_box(i+22,55-h,1,2*h+3,0x000d);
        hud95_px(i+22,56-h,0xffef);
        hud95_px(i+22,56+h,0xffef);
        for (int j=1-h;j<h;j++) if (i*i+j*j<=25 && i*i+j*j>5) hud95_px(i+22,56+j,0xffef);
    }
    if (s->label_time>0) hud95_text(s->label,144,48,184,0xfff0);
}
static void hud95_line(const char *text,int v,int y,float scale,u16 color) {
    if (!text[0]) return;
    hud95_text(text,128,v,246,color);
    hud95_quad(0,v,256,16,200-128*scale,y,256*scale,16*scale,1);
}
static void hud95_layout(const Hud95 *s,float scale) {
    memset(hud95_pixels,0,256*128*2);
    float z=.9f+.3f*(fminf(1.6f,fmaxf(1,scale))-1);
    /* Fit two concurrent notifications and the sneak label in the 86 px
     * above the eye. Scale the cluster as a unit so baselines never meet. */
    if (s->enemy && *s->message && *s->note && s->sneak && s->label_time>0)
        z=fminf(z,.9f);
    hud95_compass(s);
    hud95_quad(24,0,208,20,200-104*z,2,208*z,20*z,1);
    if (s->enemy) {
        hud95_enemy(s);
        hud95_quad(24,20,208,26,200-104*z,2+20*z,208*z,26*z,1);
    }
    if (s->sneak) {
        hud95_eye(s);
        hud95_quad(0,46,44,20,200-22*z,98-10*z,44*z,20*z,1);
        if (s->label_time>0)
            hud95_quad(48,48,192,16,200-96*z,98-26*z,192*z,16*z,fminf(1,3*s->label_time));
    }
    int y=s->enemy?(int)ceilf(2+46*z):25;
    float t=!s->enemy && (s->ammo || s->charged)?fminf(z,.84f):z;
    hud95_line(s->note,66,y,t,0xfda0);
    hud95_line(s->message,82,y+(*s->note?(int)ceilf(16*t):0),t,0xfff0);
    y+=(!!*s->note+!!*s->message)*(int)ceilf(16*t);
    if (s->ammo) {
        hud95_text(s->arrows,64,98,118,0xfff0);
        hud95_quad(0,98,128,16,397-128*.68f,26,128*.68f,16*.68f,1);
    }
    if (s->charged) {
        hud95_box(132,100,64,4,0x111c);
        hud95_box(133,101,(int)(62*fmaxf(0,fminf(1,s->charge))),2,0xb8ff);
        hud95_quad(132,100,64,4,328,39,64,4,1);
    }
    if (s->float_n) hud95_pin(210,98,OSK_HUD_MARK_QUEST);
    for (u32 i=0;i<s->float_n && i<sizeof s->targets/sizeof *s->targets;i++) {
        float x=s->targets[i].x*(400.f/OSK_HUD_W),tip=s->targets[i].y*(240.f/OSK_HUD_H);
        if (tip>174 || tip<42 || (fabsf(x-200)<145 && tip<y+16)) continue;
        if (s->sneak && s->label_time>0 && fabsf(x-200)<106 && tip>98-26*z && tip<106) continue;
        if (fabsf(x-200)<30 && tip>(s->sneak?85:106)) continue;
        if (fabsf(x-200)<130 && tip>126) continue;
        if (x>304 && tip<60 && (s->ammo || s->charged)) continue;
        hud95_quad(205,98,10,16,x-5,tip-16,10,16,s->targets[i].alpha);
    }
    /* Short coloured edge flashes reserve the entire lower band for dialogue. */
    hud95_box(0,114,4,8,s->hurting?0xf71f:0xe11f);
    hud95_box(4,114,4,8,0x59ff);
    hud95_box(8,114,4,8,0x6e5f);
    for (int i=0;i<2;i++) {
        if (s->damage>0 || s->hurting)
            hud95_quad(0,114,4,8,i?397:0,32,3,158,fmaxf(s->hurting?.3f:0,s->damage*2));
        float event=i?s->stamina:s->magic;
        if (event>0) hud95_quad(i?8:4,114,4,8,i?365:5,165,30,3,event);
    }
}
