#include "world/world.h"
// Bridge the Test 37 horizon to the camera and texture convention of OpenSK.
typedef struct { C3D_FVec eye; C3D_Mtx view; float fov; const C3D_Mtx *near_matrix; } Camera;
static struct { int origin_cx,origin_cy; } pack;
static int cur_region,calls,triangles;
float rw_origin_x,rw_origin_y;
static bool mist=true,use_maps=true;
static C3D_FogLut haze;
static C3D_Tex clouds,water_tex;
static unsigned sky_frames,tree_cards,building_cards,wet_cells;
static FILE *open_data_file(const char *name,const char *mode) {
    char path[96];
    snprintf(path,sizeof path,"sdmc:/3ds/OpenSK/%s",name);
    return fopen(path,mode);
}
static void record(const char *msg,bool unused) { (void)unused; OSK_LOGI("CTR91 %s",msg); }
static bool visible(const Camera *cam,const RwDraw *b,float far) {
    float x=b->center[0]-cam->eye.x,y=b->center[1]-cam->eye.y,r=b->radius;
    if (x*x+y*y>(far+r)*(far+r)) return false;
    ClipBox box;
    for (int k=0;k<3;k++) {
        box.corner[0][k]=b->center[k]-r;
        box.corner[1][k]=b->center[k]+r;
    }
    return box_visible(&box,31);
}
static void buffers(RwVertex *v,float *uv) {
    C3D_BufInfo *buf=C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf,v,sizeof *v,2,0x10);
    BufInfo_Add(buf,uv,8,1,2);
}
#define HZ_APP
#define HZ_CACHE111
#define bind_program(program,matrix_) C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,matrix_)
static u32 ctr_horizon_fog=0xffe3cbae;
#define HORIZON_FOG_COLOR ctr_horizon_fog
#define horizon_free horizon_free_test37
#include "gfx/ctr/horizon.inc"
#undef HZ_CACHE111
#undef horizon_free
#undef HORIZON_FOG_COLOR
#undef bind_program
#undef HZ_APP

enum { SKY_N=33*5, SKY_INDICES=32*4*6, SUN_N=32*3, WATER_N=25*81 };
typedef struct {
    RwVertex sky[SKY_N+SUN_N],water[WATER_N];
    float sky_uv[2*(SKY_N+SUN_N)],water_uv[2*WATER_N];
    u16 idx[25*64*6];
    u16 dome[SKY_INDICES];
} Exterior;
static Exterior *fx;
#include "dome162.h"
#include "sky_ctr.h"
static void horizon_free(void) { horizon_free_test37(); sky_ctr_shutdown(); }
static bool backdrop(C3D_Tex *tex,const char *name,int w,int h) {
    FILE *fp=NULL;
    if (tex==&clouds) {
        fp=open_data_file("sky184.bin","rb");
        char magic[4];
        packed184=fp && !fseek(fp,0,SEEK_END) && ftell(fp)==4+2*w*h &&
                  !fseek(fp,0,SEEK_SET) && fread(magic,1,4,fp)==4 && !memcmp(magic,"SKY4",4);
        if (fp && !packed184) { fclose(fp); fp=NULL; }
    }
    if (!fp) fp=open_data_file(name,"rb");
    if (!fp) return false;
    bool mip=tex==&water_tex && use_mips;
    bool ok=(mip?C3D_TexInitMipmap(tex,w,h,GPU_RGB565):C3D_TexInit(tex,w,h,GPU_RGB565)) &&
            fread(tex->data,2,w*h,fp)==w*h;
    fclose(fp);
    if (!ok) return false;
    if (mip) filter565(tex);
    C3D_TexSetFilter(tex,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(tex,GPU_REPEAT,GPU_REPEAT);
    C3D_TexFlush(tex);
    /* A fixed, frequently sampled 1 MiB image. Copy once outside the frame;
     * leave room for both Wide targets and fall back on fragmentation. */
    if (vram111 && tex==&clouds && vramSpaceFree()>=tex->size+2560u*1024) {
        C3D_Tex local={0};
        if (C3D_TexInitVRAM(&local,w,h,GPU_RGB565)) {
            C3D_TexUpload(&local,tex->data);
            C3D_TexSetFilter(&local,GPU_LINEAR,GPU_LINEAR);
            C3D_TexDelete(tex);
            *tex=local;
            clouds_in_vram111=true;
            OSK_LOGI("CTR111 clouds in VRAM %u KiB",(unsigned)tex->size/1024);
        }
    }
    return true;
}
static bool exterior_init(void) {
    clouds_in_vram111=false;
    fx=linearAlloc(sizeof *fx);
    if (!fx || !horizon_load()) return false;
    if (!backdrop(&hz_colour,"ridge74.bin",1024,1024) ||
        !backdrop(&clouds,"clouds26.bin",1024,512) ||
        !backdrop(&water_tex,"water25.bin",128,128)) return false;
    C3D_TexSetWrap(&hz_colour,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
    C3D_TexSetWrap(&clouds,GPU_REPEAT,GPU_CLAMP_TO_EDGE);
    if (packed184) init_views184();
    FogLut_Exp(&haze,.000112f,2.f,12.f,7800.f);
    C3D_FogLutBind(&haze);
    C3D_FogColor(0xe3cbae);
    dome162();
    unsigned ni=0;
    for (int c=0;c<25;c++) for (int y=0;y<8;y++) for (int x=0;x<8;x++) {
        u16 a=c*81+y*9+x,idx[]={a,a+1,a+9,a+9,a+1,a+10};
        memcpy(fx->idx+ni,idx,sizeof idx); ni+=6;
    }
    GSPGPU_FlushDataCache(fx,sizeof *fx);
    sky_ctr_init();
    return true;
}
static void exterior_draw(const OskAppFrame *f,const C3D_Mtx *view,const C3D_Mtx *mvp) {
    const float *p=f->view.cam_pos;
    Camera cam={FVec3_New(p[0],p[1],p[2]),*view,f->view.fov_y,mvp};
    sky_ctr_draw(f,mvp);
    if (!pipeline161) join149();
    float fog[3];
    memcpy(fog,f->view.fog_color,sizeof fog);
    atmosphere185(&f->view,fog);
    ctr_horizon_fog=f->view.env_valid ? sky_ctr_rgba(fog[0],fog[1],fog[2],1.f) : 0xffe3cbae;
    C3D_FogColor(ctr_horizon_fog&0xffffff);
    pack.origin_cx=(int)floorf(p[0]/4096)-RW_CELLS_X/2;
    pack.origin_cy=(int)floorf(p[1]/4096)-RW_CELLS_Y/2;
    rw_origin_x=pack.origin_cx*4096.f; rw_origin_y=pack.origin_cy*4096.f;
    cur_region=(pack.origin_cy+256)*1024+pack.origin_cx+256;
    calls=triangles=0;
    if (omit107!=NO_HORIZON107) draw_horizon(&cam,true,true);
    join149(); /* Also cover absent horizon, failed stream and no cards. */
    sky_frames++; tree_cards+=hz_trees; building_cards+=hz_buildings;
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    C3D_FogGasMode(GPU_FOG,GPU_PLAIN_DENSITY,false);
}
static void river_draw(const OskAppFrame *f) {
    const OskWorldCell *cells[25];
    unsigned count=osk_world_ready_cells(cells,25),n=0;
    const float *eye=f->view.cam_pos;
    float time=(osGetTime()%1000000)*.001f;
    float flow_x=fmodf(time*.035f,1),flow_y=fmodf(time*.087f,1);
    for (unsigned i=0;i<count && i<25;i++) {
        const OskCellHeader *h=cells[i]->hdr;
        if (!h || !(h->flags&OSK_CELLF_HAS_WATER) || h->world_form_id!=0x3c) continue;
        float x=h->grid_x*4096.f,y=h->grid_y*4096.f,z=h->water_height;
        if (!isfinite(z) || z<h->bounds_min[2]-1 || z>1e6f) continue;
        ClipBox box={.corner={{x,y,z},{x+4096,y+4096,z}}};
        if (!box_visible(&box,31)) continue;
        for (int j=0;j<81;j++) {
            unsigned k=n*81+j;
            float wx=x+j%9*512,wy=y+j/9*512,dx=wx-eye[0],dy=wy-eye[1],dz=fabsf(z-eye[2]);
            float g=1-dz/sqrtf(dx*dx+dy*dy+dz*dz+1),t=g*g;
            float w=.035f*sinf(wx*.004f+wy*.006f+time*1.7f);
            fx->water[k]=(RwVertex){{wx,wy,z},{.1f+.4f*t+w,.4f+.32f*t+w,.49f+.36f*t+w,.57f+.31f*t}};
            fx->water_uv[2*k]=wx/730-flow_x+w*.32f;
            fx->water_uv[2*k+1]=wy/530+flow_y+w*.21f;
        }
        n++;
    }
    if (!n) return;
    wet_cells+=n;
    GSPGPU_FlushDataCache(fx->water,n*81*sizeof(RwVertex));
    GSPGPU_FlushDataCache(fx->water_uv,n*162*sizeof(float));
    if (omit107!=NO_TEXTURE107) C3D_TexBind(0,&water_tex);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
    buffers(fx->water,fx->water_uv);
    C3D_DrawElements(GPU_TRIANGLES,n*384,C3D_UNSIGNED_SHORT,fx->idx);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
}
