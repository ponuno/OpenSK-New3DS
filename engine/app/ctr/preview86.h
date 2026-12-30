#include "asset/stream.h"
#include "asset/resource.h"
#include "ui/ui_model.h"
#include "core/frame.h"

// Keep the world's geometry cache intact while the movie owns the screen.
// Only the UI stream and the usual diffuse-page LRU are used here.
static OskDrawList *objects86;
static const OskFrameView *camera86;
static unsigned triangles86,mapped86;
static bool loading93;
static float spin86,tilt86;
#include "magic88.h"
static bool prepare86(const OskInput *in) {
    triangles86=mapped86=sprites88=missing88=0;
    if (tab83==MAGIC83) {
        if (!file88 && !loaded_frames84) open_fx88();
        if (sign88!=osk_ui_swf_item()) { release88(); sign88=osk_ui_swf_item(); }
    }
    osk_frame_next();
    osk_stream_pump(1000);
    spin86+=in->rx*.085f;
    tilt86+=in->ry*.085f;
    osk_ui_model_tick(in,&scene->view,1.f/30);
    osk_res_update();
    int ready=osk_ui_model_draws(&camera86,&objects86);
    if (tab83==REQUEST93) return ready;
    return osk_ui_swf_item() && (ready || tab83==MAGIC83);
}

#include "spell87.h"

static void preview86(void) {
    batch84();
    if (tab83==MAGIC83 && nfx88) { render88(); return; }
    if (!objects86->count) { sign86(); return; }
    unsigned first=vertices84,ni=0;
    struct { unsigned start,count,tex; } parts[64];
    unsigned count=0;
    float lo[3]={INFINITY,INFINITY,INFINITY},hi[3]={-INFINITY,-INFINITY,-INFINITY};
    reads=0;
    for (unsigned i=0;i<objects86->count && count<64;i++) {
        const OskDrawItem *d=objects86->items+i;
        if (!d->mesh || !d->world || (uintptr_t)d->mesh<0x14000000u || (uintptr_t)d->mesh>=0x20000000u) continue;
        const u8 *base=(const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h=(const void *)base;
        if (h->magic!=OSK_MESH_MAGIC || d->submesh>=h->submesh_count || h->vertex_stride<20) continue;
        const OskSubmesh *sub=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
        if (!sub->index_count || sub->material>=h->material_count ||
            vertices84>MAX84*6-1024 || sub->vertex_count>MAX84*6-vertices84-1024 || sub->index_count>65536-ni) continue;
        const OskMaterial *mat=(const OskMaterial *)(base+h->material_offset)+sub->material;
        unsigned tex=lookup_map(mat->diffuse_key);
        mapped86+=tex!=0;
        parts[count++]=(typeof(*parts)){ni,sub->index_count,tex};
        const u16 *idx=(const u16 *)(base+h->index_offset)+sub->index_first;
        for (unsigned j=0;j<sub->index_count;j++) stream84->idx[ni++]=vertices84+idx[j];
        const u8 *src=base+h->vertex_offset+sub->vertex_first*h->vertex_stride;
        for (unsigned j=0;j<sub->vertex_count;j++,src+=h->vertex_stride) {
            RwVertex *v=stream84->v+vertices84;
            const s16 *q=(const s16 *)src;
            const s8 *n=(const s8 *)(src+8);
            float p[3],dot=0;
            for (int k=0;k<3;k++) p[k]=q[k]*h->pos_scale[k]+h->pos_bias[k];
            for (int k=0;k<3;k++) {
                const float *r=d->world+4*k;
                float f=r[0]*p[0]+r[1]*p[1]+r[2]*p[2]+r[3];
                lo[k]=fminf(lo[k],f); hi[k]=fmaxf(hi[k],f);
                v->xyz[k]=f;
                dot+=(r[0]*n[0]+r[1]*n[1]+r[2]*n[2])*camera86->sun_dir[k];
            }
            float length=hypotf(hypotf(d->world[0],d->world[1]),d->world[2]);
            float light=.7f+.30f*fmaxf(0,dot/(127*fmaxf(.001f,length)));
            for (int k=0;k<3;k++) v->rgba[k]=(.6f+.4f*src[16+k]/255.f)*light;
            v->rgba[3]=1;
            for (int k=0;k<2;k++) stream84->uv[vertices84][k]=model_uv(((const u16*)src)[6+k])*mat->uv_scale[k]+mat->uv_offset[k];
            stream84->uv[vertices84][1]=1-stream84->uv[vertices84][1];
            vertices84++;
        }
    }
    if (!ni) { if (tab83==MAGIC83) sign86(); return; }
    const bool loot=!loading93 && osk_ui_screen()==OSK_UI_CONTAINER;
    const bool lock=!loading93 && osk_ui_screen()==OSK_UI_LOCK;
    float width=hi[0]-lo[0],height=hi[2]-lo[2];
    float angle=height>width*3?.41f:0,c=cosf(angle),s=sinf(angle);
    float fit=fminf(158/fmaxf(1,c*width+s*height),202/fmaxf(1,c*height+s*width));
    bool shelf=!loading93 && (tab83==ITEMS83 || tab83==MAGIC83);
    if (shelf) {
        angle=height>width*2?1.12f:0;
        c=cosf(angle); s=sinf(angle);
        fit=fminf(315/fmaxf(1,c*width+s*height),112/fmaxf(1,c*height+s*width));
    } else if (loot) {
        fit=fminf(140/fmaxf(1,c*width+s*height),202/fmaxf(1,c*height+s*width));
    } else if (loading93 || tab83==REQUEST93) {
        c=1; s=0;
        fit=fminf(352/fmaxf(1,width),212/fmaxf(1,height));
    }
    /* LKCL rotates the pick around (-14.52,10.36) in the XZ plane.
       Reserve room above it for the handle, even while the pick is horizontal. */
    float cx=lock?-14.52f:(hi[0]+lo[0])*.5f;
    float cz=lock?31.f:(hi[2]+lo[2])*.5f;
    if (lock) fit=.81f;
    float offset=loot?-.60f:0.f;
    for (unsigned j=first;j<vertices84;j++) {
        float *p=stream84->v[j].xyz;
        float x=p[0]-cx,y=p[1]-(hi[1]+lo[1])*.5f,z=p[2]-cz;
        p[0]=(shelf?.46f:0)+(z*c+x*s)*fit/120;
        p[1]=offset+(x*c-z*s)*fit/200;
        p[2]=-.5f-.95f*y/fmaxf(1,hi[1]-lo[1]);
    }
    GSPGPU_FlushDataCache(stream84->idx,ni*2);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    C3D_AlphaTest(true,GPU_GREATER,48);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    C3D_TexEnvScale(env,C3D_RGB,GPU_TEVSCALE_2);
    for (unsigned i=0;i<count;i++) {
        C3D_TexBind(0,&maps[parts[i].tex].tex);
        C3D_DrawElements(GPU_TRIANGLES,parts[i].count,C3D_UNSIGNED_SHORT,stream84->idx+parts[i].start);
    }
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_TexEnvScale(env,C3D_RGB,GPU_TEVSCALE_1);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    start84=vertices84;
    triangles86=ni/3;
}
