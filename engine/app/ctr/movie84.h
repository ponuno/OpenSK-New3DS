// OpenSK movie host. A menu owns the top target while the world is paused.
#include "ui/ui_swf.h"
#include "ui/ui_swf_int.h"
#include "ui/menu_art.h"
#include "core/log.h"
enum { MAX84=4096, PAGES84=40 };
static struct Page84 { C3D_Tex tex; float u,v; bool borrowed; } pages84[PAGES84];
static struct Stream84 { RwVertex v[MAX84*6]; float uv[MAX84*6][2]; u16 idx[65536]; } *stream84;
static unsigned vertices84,start84,texture84;
static int current84;
enum { REQUEST93=JOURNAL83+1 };
static OskUiScreen screens84[]={OSK_UI_NONE,OSK_UI_SKILLS,OSK_UI_MAGIC,OSK_UI_INVENTORY,OSK_UI_MAP,OSK_UI_PAUSE,OSK_UI_NONE};
static unsigned tile84(unsigned x,unsigned y,unsigned w) {
    return (y&~7u)*w+(x&~7u)*8+(x&1)+2*(y&1)+2*(x&2)+4*(y&2)+4*(x&4)+8*(y&4);
}
#include "prompt93.h"
#include "subtitles96.h"
#include "hud95.h"
static unsigned spread84(unsigned n) {
    n=(n|(n<<4))&0x0f0f;
    n=(n|(n<<2))&0x3333;
    return (n|(n<<1))&0x5555;
}
static u16 pack84(unsigned r,unsigned g,unsigned b,unsigned a) {
    return (u16)(((r>>4)<<12)|((g>>4)<<8)|((b>>4)<<4)|(a>>4));
}
static u16 average84(const u8 px[][4],unsigned n) {
    unsigned r=0,g=0,b=0,a=0;
    for (unsigned i=0;i<n;i++) {
        unsigned w=px[i][3];
        a+=w; r+=px[i][0]*w; g+=px[i][1]*w; b+=px[i][2]*w;
    }
    if (!a) return 0;
    return pack84((r+a/2)/a,(g+a/2)/a,(b+a/2)/a,(a+n/2)/n);
}
// Vita pages interleave Y first, within squares along the longer axis.
static void block84(const SwfImage *im,unsigned x,unsigned y,unsigned step,u16 *out,unsigned stride) {
    unsigned w=im->w/4,h=im->h/4,m=w<h?w:h;
    unsigned off=((w>h?x:y)&~(m-1))*m+spread84(y&(m-1))+2*spread84(x&(m-1));
    const u8 *b=im->px+16*off;
    u8 a[8]={b[0],b[1]},rgb[4][4]={{0}};
    int n=a[0]>a[1]?7:5;
    for (int i=1;i<n;i++) a[i+1]=((n-i)*a[0]+i*a[1])/n;
    if (n==5) { a[6]=0; a[7]=255; }
    for (int i=0;i<2;i++) {
        u16 c=b[8+2*i]+256*b[9+2*i];
        rgb[i][0]=(c>>11)*255/31;
        rgb[i][1]=((c>>5)&63)*255/63;
        rgb[i][2]=(c&31)*255/31;
    }
    for (int j=0;j<3;j++) {
        rgb[2][j]=(2*rgb[0][j]+rgb[1][j]+1)/3;
        rgb[3][j]=(rgb[0][j]+2*rgb[1][j]+1)/3;
    }
    u64 abits=0;
    for (int k=0;k<6;k++) abits|=(u64)b[2+k]<<(8*k);
    u32 cbits=b[12]|(b[13]<<8)|(b[14]<<16)|((u32)b[15]<<24);
    u8 px[16][4];
    for (int i=0;i<16;i++) {
        const u8 *c=rgb[(cbits>>(2*i))&3];
        px[i][0]=c[0]; px[i][1]=c[1]; px[i][2]=c[2]; px[i][3]=a[(abits>>(3*i))&7];
    }
    if (step==1) {
        for (int i=0;i<16;i++)
            out[tile84(4*x+i%4,4*y+i/4,stride)]=pack84(px[i][0],px[i][1],px[i][2],px[i][3]);
    } else if (step==2) {
        for (int gy=0;gy<2;gy++) for (int gx=0;gx<2;gx++) {
            u8 group[4][4];
            for (int dy=0;dy<2;dy++) for (int dx=0;dx<2;dx++)
                memcpy(group[dy*2+dx],px[(gy*2+dy)*4+gx*2+dx],4);
            out[tile84(2*x+gx,2*y+gy,stride)]=average84((const u8 (*)[4])group,4);
        }
    } else {
        out[tile84(x,y,stride)]=average84((const u8 (*)[4])px,16);
    }
}
#include <osk/skillsky.h>
/* begin_layer84 fences the world before a paused statsmenu opens. Its
 * textures can reuse the vertex bank until close84 releases the movie. */
static unsigned skill_bytes95;
static bool page_alloc95(struct Page84 *p,unsigned w,unsigned h,GPU_TEXCOLOR fmt) {
    if (current84!=SKILLS83 || !screen.models || !osk_app_is_paused())
        return C3D_TexInit(&p->tex,w,h,fmt);
    unsigned size=w*h*(fmt==GPU_A8?1:2),at=(skill_bytes95+127)&~127u;
    if (at+size>sizeof screen.models->v) return false;
    if (!at) {
        saved.count=0;
        memset(cache,0,sizeof cache);
        cursor=0;
        arena_end=CAP;
    }
    p->tex=(C3D_Tex){.data=(u8*)screen.models->v+at,.size=size,.width=w,.height=h,.fmt=fmt};
    p->borrowed=true;
    skill_bytes95=at+size;
    return true;
}
/* Each 256x256 BC3 square occupies one contiguous 64 KiB Morton tile.
 * Decode directly into PICA memory instead of retaining the 3.13 MiB file. */
int ctr95_skill_sky(OskFile *f,u32 size,OskSkillArt *art,int *img) {
    OskSkillSkyHeader h;
    if (osk_file_read_at(f,0,&h,sizeof h)!=sizeof h || h.magic!=OSK_SKILLSKY_MAGIC ||
        h.version!=OSK_SKILLSKY_VERSION || h.size!=size) return 0;
    u8 *buf=malloc(65536);
    bool buf_linear=false;
    /* The normal heap can be too fragmented for this short-lived tile even
       when linear memory still has a contiguous page available. */
    if (!buf) { buf=linearAlloc(65536); buf_linear=buf!=NULL; }
    if (!buf) return 0;
    const unsigned widths[]={4096,1024,512},heights[]={512,1024,256};
    for (unsigned i=0;i<OSK_SKILLSKY_IMAGES;i++) {
        unsigned w=widths[i],height=heights[i],at=h.image[i].at;
        if (h.image[i].w!=w || h.image[i].h!=height || at>size || w*height>size-at) goto fail;
        int id=1;
        while (id<PAGES84 && pages84[id].tex.data) id++;
        if (id==PAGES84) goto fail;
        struct Page84 *p=pages84+id;
        unsigned step=i==OSK_SKILLSKY_STAR?2:4;
        if (!page_alloc95(p,w/step,height/step,GPU_RGBA4)) goto fail;
        img[i]=id;
        p->u=p->v=1;
        SwfImage tile={256,256,2,buf};
        unsigned side=height/256;
        for (unsigned y=0;y<side;y++) for (unsigned x=0;x<w/256;x++) {
            unsigned index=(x/side)*side*side+spread84(y)+2*spread84(x%side);
            if (osk_file_read_at(f,at+index*65536,buf,65536)!=65536) goto fail;
            u16 *dst=(u16*)p->tex.data+tile84(x*256/step,y*256/step,w/step);
            for (unsigned v=0;v<64;v++) for (unsigned u=0;u<64;u++)
                block84(&tile,u,v,step,dst,w/step);
        }
        C3D_TexSetFilter(&p->tex,GPU_LINEAR,GPU_LINEAR);
        C3D_TexSetWrap(&p->tex,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
        C3D_TexFlush(&p->tex);
    }
    memcpy(art,h.art,sizeof h.art);
    if (buf_linear) linearFree(buf); else free(buf);
    return 1;
fail:
    if (buf_linear) linearFree(buf); else free(buf);
    return 0; /* sky_close releases all successfully allocated image IDs */
}
#include "letters113.h"
#include "core/letters.h"
static int image84(const SwfImage *im) {
    if (!im->w || !im->h || im->w>4096 || im->h>4096 || im->fmt>3) return 0;
    bool glyph=im->fmt==1 || im->fmt==3;
    // Keep 16-bit pages inside PICA's 1024 limit and the small VRAM budget.
    // A8 glyph pages keep their resolution so text edges survive minification.
    unsigned step=1;
    if (im->fmt==3) {
        if (im->w<4 || im->h<4 || (im->w&(im->w-1)) || (im->h&(im->h-1))) return 0;
        while (im->w/step>1024 || im->h/step>1024) step*=2;
    } else if (im->fmt==1) {
        if (im->w>1024 || im->h>1024) return 0;
    } else {
        while (im->w/step>1024 || im->h/step>1024) step*=2;
        if ((im->w/step>=1024 && im->h/step>=256) || (im->h/step>=1024 && im->w/step>=256)) step*=2;
    }
    unsigned tw=im->w/step,th=im->h/step,w=8,h=8;
    while (w<tw) w*=2;
    while (h<th) h*=2;
    if (w>1024 || h>1024) return 0;
    int id=1;
    while (id<PAGES84 && pages84[id].tex.data) id++;
    if (id==PAGES84) return 0;
    struct Page84 *p=pages84+id;
    while (!page_alloc95(p,w,h,glyph?GPU_A8:GPU_RGBA4)) {
        /* Linear RAM can be fragmented after travel. Downsample the page
           before evicting scenery; DXT blocks support steps 1, 2 and 4. */
        if (step<(im->fmt==1?2u:4u) && tw>=16 && th>=16 && !(tw&1) && !(th&1)) {
            step*=2; tw/=2; th/=2; w/=2; h/=2;
            OSK_LOGI("CTR93 compact UI texture %ux%u step %u",w,h,step);
            continue;
        }
        /* Movie uploads run after the GPU fence. Keep the current scene pinned. */
        unsigned old=residency121?victim121(true):0;
        if (!residency121) for (unsigned j=1;j<map_count;j++)
            if (maps[j].tex.data && maps[j].stamp!=epoch &&
                (!old || maps[j].stamp<maps[old].stamp)) old=j;
        if (old) {
            loaded121[old>>5]&=~(1u<<(old&31));
            resident_bytes-=map_size96(&maps[old].tex);
            C3D_TexDelete(&maps[old].tex);
            maps[old].tex=(C3D_Tex){0};
            evictions++;
            continue;
        }
        OSK_LOGW("CTR91 UI texture %ux%u (%u) failed",w,h,(unsigned)im->fmt);
        return 0;
    }
    p->u=(float)tw/w; p->v=(float)th/h;
    memset(p->tex.data,0,p->tex.size);
    if (im->fmt==3) {
        for (unsigned y=0;y<im->h/4;y++) for (unsigned x=0;x<im->w/4;x++)
            glyph113(im->px,im->w,im->h,x,y,step,p->tex.data,w);
    } else if (im->fmt==2) {
        for (unsigned y=0;y<im->h/4;y++) for (unsigned x=0;x<im->w/4;x++)
            block84(im,x,y,step,p->tex.data,w);
    } else if (im->fmt==1) {
        for (unsigned y=0;y<th;y++) for (unsigned x=0;x<tw;x++) {
            const u8 *src=im->px+step*(y*im->w+x);
            ((u8*)p->tex.data)[tile84(x,y,w)]=step==1?src[0]:
                (src[0]+src[1]+src[im->w]+src[im->w+1]+2)/4;
        }
    } else for (unsigned y=0;y<th;y++) for (unsigned x=0;x<tw;x++) {
        unsigned r=0,g=0,b=0,a=0;
        for (unsigned dy=0;dy<step;dy++) for (unsigned dx=0;dx<step;dx++) {
            const u8 *c=im->px+4*((y*step+dy)*im->w+x*step+dx);
            unsigned al=c[3]; a+=al; r+=c[0]*al; g+=c[1]*al; b+=c[2]*al;
        }
        u16 v=0;
        if (a) {
            unsigned n=step*step;
            v=pack84((r+a/2)/a,(g+a/2)/a,(b+a/2)/a,(a+n/2)/n);
        }
        ((u16*)p->tex.data)[tile84(x,y,w)]=v;
    }
    C3D_TexSetFilter(&p->tex,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(&p->tex,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
    C3D_TexFlush(&p->tex);
    return id;
}
static void free84(int id) {
    if (id<=0 || id>=PAGES84 || !pages84[id].tex.data) return;
    if (!pages84[id].borrowed) C3D_TexDelete(&pages84[id].tex);
    memset(pages84+id,0,sizeof pages84[id]);
}
static void batch84(void) {
    if (vertices84==start84) return;
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexBind(0,texture84?&pages84[texture84].tex:&maps[0].tex);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    if (texture84 && pages84[texture84].tex.fmt==GPU_A8)
        C3D_TexEnvFunc(env,C3D_RGB,GPU_REPLACE);
    C3D_DrawArrays(GPU_TRIANGLES,start84,vertices84-start84);
    start84=vertices84;
}
static bool layout86,inspect86;
#include "text93.h"
static void poly84(int id,const SwfQuad *q) {
    if (id<0 || id>=PAGES84 || vertices84>=MAX84*6 || !(q->rgba>>24)) return;
    if (ui_swf.menu==&swf_menu_talk && q->y[0]+q->y[2]>=1008.f) return;
    SwfQuad moved;
    if (layout86) {
        float x=(q->x[0]+q->x[2])*.5f,y=(q->y[0]+q->y[2])*.5f;
        float sx=1,sy=1,ox=0,oy=0;
        if (ui_swf.menu==&swf_menu_container) {
            /* The selected row is at y=279. Keep the two columns when
               browsing categories; the item card lives on the touch screen. */
            bool item=osk_ui_swf_item()!=0;
            if (x>390 || y>480 || (item && x<157)) return;
            sx=sy=item?2.55f:2.4f;
            ox=item?-157*sx:0;
            oy=240-279*sy;
        } else if (tab83==JOURNAL83) {
            // The top screen shows the quest page's detail pane; the bottom
            // panel carries the quest list. Both stay inside 400x240.
            sx=sy=2.f;
            ox=-350.f*sx; oy=-74.f*sy;
        } else if (tab83==SKILLS83) {
            sx=sy=1.5f;
            ox=480*(1-sx); oy=-34;
        } else if (tab83==MAP83 && y>488) return;
        moved=*q;
        for (int k=0;k<4;k++) {
            moved.x[k]=q->x[k]*sx+ox;
            moved.y[k]=q->y[k]*sy+oy;
        }
        q=&moved;
    }
    q=text93_quad(q,&moved,id && pages84[id].tex.fmt==GPU_A8);
    if ((unsigned)id!=texture84) { batch84(); texture84=id; }
    const int corner[]={0,1,3,3,1,2};
    for (int i=0;i<6;i++) {
        int k=corner[i];
        RwVertex *v=stream84->v+vertices84;
        v->xyz[0]=1-q->y[k]/272.f;
        v->xyz[1]=1-q->x[k]/480.f;
        v->xyz[2]=-.5f;
        for (int j=0;j<4;j++) v->rgba[j]=((q->rgba>>(8*j))&255)/255.f;
        stream84->uv[vertices84][0]=(k==1 || k==2?q->u1:q->u0)*pages84[id].u;
        stream84->uv[vertices84][1]=1-(k>=2?q->v1:q->v0)*pages84[id].v;
        vertices84++;
    }
}
static void begin_layer84(bool menu) {
    acquired=false;
    acquire_frame(); // Fence the last reader before freeing or rewriting pages.
    /* SWF vertices are in clip space. Draw to the linked output so menus
       retain native text resolution even when the world uses PICA-SR. */
    C3D_RenderTarget *top=wide93_active?wide93_top:screen.top;
    /* Native 400px output is the only mode without a scene texture. Save
       its 8-row tile bands once, before the first menu clears the target.
       GX texture-copy widths and gaps are in 16-byte units. */
    if (menu && menu93_scene && menu93_direct) {
        /* Texture V runs opposite to the render target rows. The viewport
         * [112,512) occupies physical tile rows [0,400), not [112,512). */
        u8 *dst=(u8 *)low_tex.data;
        C3D_SyncTextureCopy(screen.top->frameBuf.colorBuf,GX_BUFFER_DIM(240*8*4/16,0),
                            (u32 *)dst,GX_BUFFER_DIM(240*8*4/16,16*8*4/16),
                            240*400*4,GX_TRANSFER_RAW_COPY(1));
        menu93_direct=false;
    }
    C3D_RenderTargetClear(top,C3D_CLEAR_ALL,0x10151aff,0);
    C3D_FrameDrawOn(top);
    C3D_Mtx m;
    Mtx_Identity(&m);
    C3D_BindProgram(&screen.shader);
    /* The first loading model can draw before LAND sets up vertex input. */
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,3);
    AttrInfo_AddLoader(attrs,1,GPU_FLOAT,4);
    AttrInfo_AddLoader(attrs,2,GPU_FLOAT,2);
    if (menu && menu93_scene && tab83!=MAP83) scene93_blit(top,menu93_low);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&m);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    C3D_FogGasMode(GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
    C3D_BufInfo *buf=C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf,stream84->v,sizeof(RwVertex),2,0x10);
    BufInfo_Add(buf,stream84->uv,8,1,2);
    vertices84=start84=texture84=0;
}
static void begin84(void) { begin_layer84(false); }
static void end84(void) {
    batch84();
    if (vertices84) {
        GSPGPU_FlushDataCache(stream84->v,vertices84*sizeof(RwVertex));
        GSPGPU_FlushDataCache(stream84->uv,vertices84*8);
    }
    C3D_TexBind(0,&maps[0].tex);
    C3D_FrameEnd(GX_CMDLIST_FLUSH);
}
#include "requests93.h"
static void setup84(void) {
    osk_ui_init();
    const OskUiItemListener il={acquired93,NULL,stored93};
    osk_ui_set_item_listener(&il);
    osk_ui_set_dialogue_font_scale(OSK_DIALOGUE_FONT_SCALE_MAX);
    const OskUiSwfHost host={image84,free84,poly84,osk_app_ui_sound,osk_app_item_sound};
    osk_ui_swf_init("sdmc:/3ds/OpenSK/",&host);
    osk_ui_letters_load("sdmc:/3ds/OpenSK/",image84);
    osk_ui_map_load("sdmc:/3ds/OpenSK/");
}
static u32 journal_quest84(void) {
    if (!ui_swf.p) return 0;
    SwfVal e=swf_path(ui_swf.p,"QuestJournalFader.Menu_mc.QuestsFader.Page_mc.TitleList_mc.List_mc.selectedEntry");
    if (e.t!=SWF_OBJ) return 0;
    return (u32)swf_tonum(ui_swf.p,swf_get(ui_swf.p,e,"formID"));
}
static unsigned loaded_frames84;
#include "card86.h"
#include "skills95.h"
#include "preview86.h"
static int panel84;
#include "map93.h"
#include "slide188.h"
static void close84(void) {
    slide188=(typeof(slide188)){0};
    skills95_column=1;
    map_free93();
    close_fx88();
    free84(plume87);
    plume87=0;
    if (current84==ITEMS83 || current84==MAGIC83 || current84==REQUEST93) osk_ui_model_shutdown();
    osk_ui_swf_picture(0);
    osk_ui_open(OSK_UI_NONE);
    osk_ui_swf_tick();
    free84(panel84);
    skill_bytes95=0;
    panel84=current84=0;
}
static C3D_Tex *canvas84(void) {
    if (!panel84) {
        for (int i=1;i<PAGES84;i++) if (!pages84[i].tex.data) {
            if (!C3D_TexInit(&pages84[i].tex,512,256,GPU_RGB565)) return NULL;
            panel84=i;
            pages84[i].u=320.f/512; pages84[i].v=240.f/256;
            C3D_TexSetFilter(&pages84[i].tex,GPU_NEAREST,GPU_NEAREST);
            break;
        }
    }
    return panel84?&pages84[panel84].tex:NULL;
}
static void mirror84(void) {
    C3D_Tex *tex=canvas84();
    if (!tex) return;
    for (unsigned x=0;x<320;x++) for (unsigned y=0;y<240;y++)
        ((u16*)tex->data)[tile84(x,y,512)]=page83[x*240+239-y];
    C3D_TexFlush(tex);
    SwfQuad q={.x={96,864,864,96},.y={0,0,544,544},.u1=1,.v1=1,.rgba=0xffffffff};
    poly84(panel84,&q);
}
#include "browser188.h"
// Invert ui_swf_map's camera rays on the resident world height field.
// The movie owns its pins, cursor, selection and navigation.
static void terrain84(const OskUiMapView *v) {
    if (!v->local && map_prepare93()) { map_draw93(v); return; }
    C3D_Tex *tex=canvas84();
    if (!tex) return;
    const float sy=sinf(v->yaw),cy=cosf(v->yaw),sd=-sinf(v->pitch),cd=cosf(v->pitch);
    const float ty=tanf(32.5f*M_PI/180)*.75f,tx=ty*960/544;
    for (int y=0;y<240;y++) {
        float up=(119.5f-y)*ty/120,along=cd+up*sd,down=fmaxf(.01f,sd-up*cd);
        for (int x=0;x<400;x++) {
            float right=(x-199.5f)*tx/200;
            float dx=(along*sy+right*cy)/down,dy=(along*cy-right*sy)/down;
            float height=v->eye[2];
            u16 color=0x1926;
            for (int k=0;k<2;k++) {
                float wx=v->local?v->centre[0]+(x-199.5f)*v->width/400:v->eye[0]+dx*height;
                float wy=v->local?v->centre[1]+(119.5f-y)*v->width*9/3840:v->eye[1]+dy*height;
                int i=(int)floorf(wx/HZ_GRID+.5f)-HZ_X0,j=(int)floorf(wy/HZ_GRID+.5f)-HZ_Y0;
                if ((unsigned)i>=HZ_WIDTH || (unsigned)j>=HZ_HEIGHT) break;
                const HzPoint *p=hz_points+j*HZ_WIDTH+i;
                if (!p->valid) break;
                color=rgb83((p->rgb[0]<<16)|(p->rgb[1]<<8)|p->rgb[2]);
                height=v->eye[2]-2*p->z;
                if (v->local) break;
            }
            ((u16*)tex->data)[tile84(x,y,512)]=color;
        }
    }
    pages84[panel84].u=400.f/512;
    C3D_TexFlush(tex);
    SwfQuad q={.x={0,960,960,0},.y={0,0,544,544},.u1=1,.v1=1,.rgba=0xffffffff};
    poly84(panel84,&q);
}
static bool capture_fav93;
static void menu84_inner(u32 held,u32 down,const circlePosition *test_look);
static void menu84(u32 held,u32 down,const circlePosition *test_look) {
    /* Skill-sky pages and the paused 3D map reuse the renderer's model arena
       only while the menu callback runs. Do not leak that temporary pause into
       replay cleanup, which can clear tab83 outside this function. */
    int paused=osk_app_is_paused();
    if (tab83) osk_app_pause(1);
    u32 revision=osk_inv_equip_revision();
    menu84_inner(held,down,test_look);
    if (revision!=osk_inv_equip_revision()) {
        OskInvEquipStats es;
        osk_inv_equip_stats(&es);
        u64 start=osGetTime();
        osk_body_prepare_menu_clips(es.weapon?es.weapon_anim:0,es.offhand_weapon?es.offhand_anim:0,
                                    es.offhand_weapon!=0,es.scroll || es.offhand_scroll);
        OSK_LOGI("CTR96 menu equip clips %u ms",(unsigned)(osGetTime()-start));
    }
    if (!tab83 || !paused) osk_app_pause(0);
}
static void menu84_inner(u32 held,u32 down,const circlePosition *test_look) {
    if (osk_ui_box_active()) {
        browse188.bottom_valid=false;
        /* Preserve the world/menu framebuffer and avoid allocating a second movie. */
        circlePosition zero={0};
        OskInput input=pad56(held,down,zero,zero);
        OskUiContext ctx={.quests=osk_quest_app_sys(),.skills=osk_app_player_skills()};
        if ((down&KEY_DUP) && box_page93) box_page93--;
        if (down&KEY_DDOWN) box_page93++;
        if (down&(KEY_A|KEY_B)) box_page93=0;
        osk_ui_update(&input,&ctx,1.f/30);
        if (skills95_question()) skills95_confirm();
        else if (osk_ui_box_active()) box_panel93();
        else if (!osk_ui_active()) {
            tab83=0;
            osk_app_pause(0);
            home83(NULL);
        } else return;
        show83(NULL);
        return;
    }
    box_page93=0;
    if (!stream84) stream84=linearAlloc(sizeof *stream84);
    if (!stream84) {
        if (tab83==REQUEST93) { osk_ui_open(OSK_UI_NONE); osk_app_pause(0); tab83=0; home83(NULL); }
        else list83(down);
        show83(NULL); return;
    }
    begin_layer84(true);
    if (current84!=tab83) {
        memory("CTR93 menu switch");
        if (tab83!=REQUEST93) close84();
        /* SWF decompression needs one contiguous block. Release cached world and
           loading-screen meshes between menus; referenced geometry is untouched. */
        osk_res_drop_cached();
        current84=tab83;
        if (shelf188()) { reset188(); start188(false); }
        loaded_frames84=0;
        row83=0;
        if (tab83<=JOURNAL83 && osk_ui_swf_has(screens84[tab83])) {
            if (tab83==ITEMS83) osk_ui_open_inventory();
            else osk_ui_open(screens84[tab83]);
        }
    }
    bool movie=tab83<=REQUEST93 && osk_ui_swf_has(screens84[tab83]);
    if (movie) {
        circlePosition move={0},look={0};
        hidCircleRead(&move); hidCstickRead(&look);
        if (test_look) look=*test_look;
        static OskInput in;
        in=pad56(held,down,move,look);
        if (!shelf188() || osk_ui_quantity_active()) slide188=(typeof(slide188)){0};
        if (shelf188() && browse188.ready && !osk_ui_quantity_active() &&
            !slide188.leaving && ((down&KEY_START) || ((down&KEY_B) && browse188.grid))) {
            start188(true);
            if (slide188.direction) browse188.drag=-1;
        }
        if (slide188.leaving && slide188.direction) {
            held=down=0;
            if (abs(slide188.offset)==320) down=KEY_START;
        }
        if (tab83==MAP83) {
            if (held&KEY_TOUCH) {
                in.lx=map_drag93[0];
                in.ly=map_drag93[1];
            }
            in.lx*=1.7f; in.ly*=1.7f;
            in.rx*=1.6f; in.ry*=1.8f;
        }
        if (shelf188() && osk_ui_quantity_active()) browse188.bottom_valid=false;
        if (shelf188() && !osk_ui_quantity_active()) {
            if (ui_swf.p && ui_swf.menu==(tab83==MAGIC83?&swf_menu_magic:&swf_menu_inventory))
                input188(held,down);
            else if (down&(KEY_START|KEY_B)) osk_ui_open(OSK_UI_NONE);
            in.buttons=in.pressed=0;
            in.lx=in.ly=0;
        }
        const OskAppCombatInfo *a=osk_app_combat_info();
        static OskUiContext c;
        c=(OskUiContext){.world_form=scene->interior?0x3c:scene->location_form,
            .interior_cell=scene->interior?scene->location_form:0,.map_world=scene->map_world,
            .map_heading=scene->map_heading,.hour=scene->hour,.day=scene->day,
            .player_heading=atan2f(-scene->view.view[8],-scene->view.view[9]),
            .quests=osk_quest_app_sys(),.skills=osk_app_player_skills(),.magic=osk_app_ui_magic(),
            .level_up=osk_app_level_up,.take_perk=osk_app_take_perk,.has_perk=osk_app_has_perk,
            .no_travel=osk_app_no_travel(),.train=osk_app_train,.crafted=osk_app_crafted,
            .picked=osk_app_lock_picked,.pick_broke=osk_app_pick_broke,.take_book=osk_app_take_book,
            .place=osk_app_place(),.playtime_ms=osk_app_playtime_ms(),.dragon_souls=osk_app_dragon_souls(),
            .player_race=osk_app_player_race(),.in_faction=osk_app_player_in_faction,
            .get_av=osk_app_player_get_av,.perks=osk_app_player_perks()};
        memcpy(c.player_pos,scene->player_pos,sizeof c.player_pos);
        memcpy(c.map_pos,scene->map_pos,sizeof c.map_pos);
        memcpy(c.av,a->av,sizeof c.av); memcpy(c.av_max,a->av_max,sizeof c.av_max);
        c.map_shown=tab83==MAP83;
        c.io_busy=osk_save_io_busy()||osk_app_saves_busy();
        const OskCgLook *plook=osk_app_player_look();
        c.player_name=plook?plook->name:NULL;
        OskUiEvent ev=osk_ui_update(&in,&c,1.f/30);
        if (ev.action==OSK_UI_ACT_SAVE || ev.action==OSK_UI_ACT_LOAD ||
            ev.action==OSK_UI_ACT_CONTINUE || ev.action==OSK_UI_ACT_OPTIONS_CHANGED ||
            ev.action==OSK_UI_ACT_WAIT_BEGIN) {
            saves93_event(ev,&c);
            if (ev.action==OSK_UI_ACT_OPTIONS_CHANGED) ctr93_sync_settings();
        }
        if (ev.action==OSK_UI_ACT_QUIT_TITLE) {
            saves93_request_quit();
            osk_ui_open(OSK_UI_NONE);
            osk_ui_swf_tick();
            end84();
            return;
        }
        if (ev.action==OSK_UI_ACT_WAIT_HOUR)
            osk_app_hour_passes(ev.slot&OSK_UI_HOUR_ASLEEP,ev.slot&OSK_UI_HOUR_FIRST,ev.slot&OSK_UI_HOUR_LAST);
        if (ev.action==OSK_UI_ACT_FAST_TRAVEL) {
            const OskUiMarker *m;
            if ((u32)ev.slot<osk_ui_map_markers(&m) && !c.no_travel)
                osk_app_fast_travel(m[ev.slot].at.world,m[ev.slot].at.arrive,m[ev.slot].at.heading);
        }
        if (tab83==JOURNAL83) {
            if (osk_ui_screen()==OSK_UI_MAP) {
                // ShowTargetOnMap from the journal opens the real Map tab.
                tab83=MAP83; current84=MAP83;
                loaded_frames84=0;
                row83=0;
            }
        }
        osk_ui_swf_tick();
        if (tab83==REQUEST93 && osk_ui_screen()==OSK_UI_INVENTORY) {
            tab83=current84=ITEMS83;
            browse188.ready=false; browse188.dirty=true;
            loaded_frames84=0;
        } else if (osk_ui_screen()!=OSK_UI_NONE && osk_ui_screen()!=screens84[tab83] &&
            osk_ui_swf_has(osk_ui_screen())) {
            screens84[REQUEST93]=osk_ui_screen();
            tab83=REQUEST93;
        }
        movie=osk_ui_box_active() || osk_ui_swf_has(screens84[tab83]);
        if (tab83==REQUEST93 && !movie) tab83=0;
        if (movie && osk_ui_screen()!=screens84[tab83]) tab83=0;
        else if (movie) {
            OskUiMapView v;
            if (tab83==MAP83 && osk_ui_map_view(&v)) terrain84(&v);
            clear_card86();
            bool native=shelf188() && ui_swf.p &&
                ui_swf.menu==(tab83==MAGIC83?&swf_menu_magic:&swf_menu_inventory);
            if (native) {
                advance188();
                if (browse188.revision!=osk_inv_player()->revision) browse188.dirty=true;
                refresh188();
                SwfQuad shade={.x={0,960,960,0},.y={0,0,544,544},.rgba=0x9a100c09};
                poly84(0,&shade);
            }
            bool prop=osk_ui_screen()==OSK_UI_LOCK || osk_ui_screen()==OSK_UI_BOOK;
            inspect86=(prop || osk_ui_screen()==OSK_UI_CONTAINER || native) && prepare86(&in);
            if (prop && inspect86) preview86();
            layout86=true;
            if (!shelf188()) osk_ui_swf_draw();
            layout86=false;
            if (ui_swf.menu==&swf_menu_container && osk_ui_swf_item() && *card.name) {
                SwfQuad marker={.x={60,74,60,46},.y={244,258,272,258},.rgba=0xff91cce6};
                poly84(0,&marker);
            }
            if (!prop && inspect86) preview86();
            if (native) top188();
            osk_ui_swf_draw_box();
            if (native && !osk_ui_box_active() && !osk_ui_quantity_active()) top_slide188();
            if (vertices84>0) {
                loaded_frames84++;
            }
        } else osk_ui_open(OSK_UI_NONE);
    }
    if (!tab83) { close84(); osk_app_pause(0); }
    else if (!movie) {
        list83(down);
        if (tab83==MAP83) {
            OskUiMapView v={.local=1,.centre={scene->map_pos[0],scene->map_pos[1]},.width=320.f*HZ_GRID/zoom83};
            terrain84(&v);
            SwfQuad pin={.x={474,486,486,474},.y={266,266,278,278},.rgba=0xff91cce6};
            poly84(0,&pin);
        } else mirror84();
    }
    end84();
    if (capture_fav93 && osk_ui_screen()==OSK_UI_FAVORITES && loaded_frames84>=7)
        capture_fav93=!land_capture("sdmc:/favorites93.bgr");
    if (movie && tab83) {
        if (skills95_question()) skills95_confirm();
        else if (osk_ui_box_active()) box_panel93();
        else if (osk_ui_quantity_active()) {
            char value[32];
            snprintf(value,sizeof value,"%ld",(long)osk_ui_quantity_value());
            background88(JOURNAL83);
            label83(0,10,320,gold83,L93(quantity),true);
            rule83(34);
            rect83(65,64,190,38,0x35424a);
            label83(0,75,320,white83,value,true);
            label83(0,123,320,silver83,L93(step),true);
            label83(0,151,320,silver83,L93(big_step),true);
            rule83(190);
            pad_button93(4,154,L93(cancel));
            pad_button93(162,154,L93(ok));
        } else if (tab83==REQUEST93 && osk_ui_screen()==OSK_UI_CONTAINER) loot_card93();
        else if (tab83==REQUEST93) request_panel93();
        else if (tab83==JOURNAL83) journal83(journal_quest84());
        else if (tab83==SKILLS83) skills95_card();
        else if (shelf188()) {
            if (!browse188.ready && slide188.direction) return;
            if (browse188.bottom_valid && !slide188.direction && !browse188.motion) return;
            list188(); bottom_slide188();
            browse188.bottom_valid=browse188.ready && !slide188.direction && !browse188.motion;
        }
        else card86();
    } else home83(NULL);
    show83(NULL);
}
