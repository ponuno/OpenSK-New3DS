/* Acquire_frame has retired the previous submission before aim83 runs.
 * One 64 KiB RGBA4 surface and one small linear triangle batch. */
#include "hud95_raster.h"
enum { HUD95_VERTS=24*6 };
static struct Hud95Batch {
    RwVertex v[HUD95_VERTS];
    float uv[HUD95_VERTS][2];
} *hud95_batch;
static C3D_Tex hud95_tex;
static int hud95_n;
static Hud95 hud95_previous;
static float hud95_scale,hud95_opacity;
static unsigned hud95_language;

static void hud95_free(void) {
    if (hud95_tex.data) C3D_TexDelete(&hud95_tex);
    if (hud95_batch) linearFree(hud95_batch);
    free(hud95_art);
    hud95_batch=NULL;
    hud95_n=0;
    hud95_pixels=NULL;
    hud95_art=NULL;
}

static bool hud95_init(void) {
    if (linearSpaceFree()<128*1024) return false;
    hud95_batch=linearAlloc(sizeof *hud95_batch);
    if (!hud95_batch || !C3D_TexInit(&hud95_tex,256,128,GPU_RGBA4)) {
        hud95_free();
        return false;
    }
    hud95_pixels=hud95_tex.data;
    C3D_TexSetFilter(&hud95_tex,GPU_NEAREST,GPU_NEAREST);
    char path[256];
    snprintf(path,sizeof path,"%shud95.bin",osk_data_root());
    FILE *f=fopen(path,"rb");
    if (f) {
        hud95_art=malloc(sizeof *hud95_art);
        if (hud95_art && (fread(hud95_art,sizeof *hud95_art,1,f)!=1 || memcmp(hud95_art->magic,"H951",4))) {
            free(hud95_art);
            hud95_art=NULL;
        }
        fclose(f);
    }
    OSK_LOGI("CTR95 HUD linear %lu art %d",(unsigned long)(hud95_tex.size+sizeof *hud95_batch),hud95_art!=NULL);
    return true;
}

static void hud95_quad(int u,int v,int w,int h,float x,float y,float width,float height,float alpha) {
    if (hud95_n+6>HUD95_VERTS) return;
    alpha*=osk_ui_settings()->hud_opacity;
    for (int i=0;i<6;i++) {
        int k=(int[]){0,1,2,2,1,3}[i],n=hud95_n++;
        hud95_batch->v[n]=(RwVertex){{1-(y+(k&2?height:0))/120.f,1-(x+(k&1?width:0))/200.f,-.5f},
                                     {1,1,1,alpha}};
        hud95_batch->uv[n][0]=(u+(k&1?w:0))/256.f;
        hud95_batch->uv[n][1]=1-(v+(k&2?h:0))/128.f;
    }
}

static void hud95_draw(const Hud95 *s) {
    if (!hud95_batch && !hud95_init()) return;
    float scale=osk_ui_settings()->hud_scale,opacity=osk_ui_settings()->hud_opacity;
    if (!hud95_n || hud95_scale!=scale || hud95_opacity!=opacity || hud95_language!=language93 ||
        memcmp(&hud95_previous,s,sizeof *s)) {
        hud95_n=0;
        hud95_layout(s,scale);
        C3D_TexFlush(&hud95_tex);
        GSPGPU_FlushDataCache(hud95_batch,sizeof *hud95_batch);
        hud95_previous=*s;
        hud95_scale=scale;
        hud95_opacity=opacity;
        hud95_language=language93;
    }
    C3D_TexBind(0,&hud95_tex);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_TEXTURE0,GPU_PRIMARY_COLOR,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
    buffers(hud95_batch->v,hud95_batch->uv[0]);
    C3D_DrawArrays(GPU_TRIANGLES,0,hud95_n);
}
