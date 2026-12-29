/* CTR exterior sky: original OskFrameView sky/cloud/sun colours, sun_disc_dir,
 * scrolling cloud layers, and the Skyrim star dome/moons/sun through the
 * existing maps58 texture cache (lookup_map).  Included by exterior.h after
 * the land_gpu.h helpers and Test 37 horizon.  The old clouds26 ridge preview
 * stays the fallback when env data is unavailable or the helper cannot alloc.
 */
#ifndef CTR_SKY_CTR_H
#define CTR_SKY_CTR_H
#include <osk/hash.h>
#include <osk/sky.h>

enum { SKY_CTR_STAR_NV=640, SKY_CTR_STAR_NI=3200, SKY_CTR_QUADS=4 };
typedef struct {
    RwVertex star_v[SKY_CTR_STAR_NV];
    float star_uv[SKY_CTR_STAR_NV][2];
    u16 star_idx[SKY_CTR_STAR_NI];
    float cloud_uv[2][SKY_N][2];
} SkyCtr;
static SkyCtr *sky_ctr;
static const void *sky_ctr_star_payload;
static bool sky_ctr_stars_ready;
static bool sky_ctr_weights_ready,sky_ctr_dome_dirty,sky_ctr_logged;
static float sky_ctr_w[5][3];
static unsigned sky_ctr_star_layers;
static unsigned sky_ctr_stars_drawn;

/* Non-owning views into the original 1 MiB backdrop allocation. The last
 * 64 KiB hold the reduced panorama for frames without weather data. */
static C3D_Tex weather184[9],panorama184;
static u64 keys184[9];
static bool packed184;
static void init_views184(void) {
    static const char *const names[]={"lower01","lower02","lower03","upper01","upper02","upper04","01","horizon01","lower04"};
    u8 *p=clouds.data;
    for (int i=0;i<9;i++) {
        char path[64];
        snprintf(path,sizeof path,"textures/sky/skyrimclouds%s.dds",names[i]);
        keys184[i]=osk_path_key(path);
        C3D_Tex *t=weather184+i;
        *t=clouds;
        t->fmt=GPU_RGBA4;
        t->width=i==7?128:256;
        t->height=i==8?64:t->width;
        t->data=p;
        t->size=t->width*t->height*2;
        C3D_TexSetWrap(t,GPU_REPEAT,GPU_REPEAT);
        p+=t->size;
    }
    panorama184=clouds;
    panorama184.width=256;
    panorama184.height=128;
    panorama184.size=65536;
    panorama184.data=p;
    OSK_LOGI("CTR184 weather textures 9 in 1024 KiB");
}

static C3D_Tex *cloud_map184(u64 key) {
    if (packed184) for (int i=0;i<9;i++)
        if (keys184[i]==key) return weather184+i;
    int id=lookup_map(key);
    return id?&maps[id].tex:NULL;
}

static void sky_ctr_init(void) {
    if (!sky_ctr) sky_ctr=linearMemAlign(sizeof *sky_ctr,128);
    if (!sky_ctr) OSK_LOGI("CTR91 sky helper unavailable");
}
static void sky_ctr_shutdown(void) {
    if (sky_ctr) { linearFree(sky_ctr); sky_ctr=NULL; }
    sky_ctr_star_payload=NULL;
    sky_ctr_stars_ready=false;
    sky_ctr_weights_ready=sky_ctr_dome_dirty=sky_ctr_logged=false;
    sky_ctr_star_layers=0;
}
static u32 sky_ctr_rgba(float r,float g,float b,float a) {
    float c[4]={r,g,b,a};
    u32 v[4];
    for (int i=0;i<4;i++) {
        float t=c[i]<0.f?0.f:c[i]>1.f?1.f:c[i];
        v[i]=(u32)(t*255.f+.5f);
    }
    return (v[3]<<24)|(v[2]<<16)|(v[1]<<8)|v[0]; /* PICA TEV colour: AABBGGRR */
}

/* Apply a bounded fraction of the weather grade to the few constant colours
 * available before rasterization. Keep dark scenes dark and grey skies grey. */
static void atmosphere185(const OskFrameView *v,float rgb[3]) {
    if (!v->env_valid || v->under_water) return;
    float y=.213f*rgb[0]+.715f*rgb[1]+.072f*rgb[2];
    float out[3];
    for (int i=0;i<3;i++) {
        const float *g=v->grade[i];
        float c=g[0]*rgb[0]+g[1]*rgb[1]+g[2]*rgb[2]+g[3];
        float limit=.12f*y;
        float delta=fmaxf(-limit,fminf(limit,.25f*(c-rgb[i])));
        out[i]=fminf(1.f,fmaxf(0.f,rgb[i]+.32f*(rgb[i]-y)+delta));
    }
    memcpy(rgb,out,sizeof out);
}

/* Existing vertex scale uniform: only terrain and static meshes. */
static void daylight185(const OskFrameView *v) {
    const float *s=v->sun_color;
    float y=.213f*s[0]+.715f*s[1]+.072f*s[2];
    float day=fminf(1.f,fmaxf(0.f,4.f*(v->sun_disc_dir[2]+.12f)));
    for (int i=0;i<3;i++) {
        float hue=fmaxf(-.09f,fminf(.09f,.35f*(s[i]-y)/(.25f+y)));
        tint185[i]=1.f+day*(.065f+hue);
    }
}

/* Skyrim's dome vertex-colour weights (gfx_sky.c k_rings/k_horizon/k_upper)
 * sampled at the five elevations of the Test 37 sky mesh. */
static void sky_ctr_weights(void) {
    static const float rings[]={-90.f,-30.f,-8.f,0.f,2.1f,3.6f,5.6f,9.7f,14.5f,18.f,19.4f,26.8f,34.9f,47.f,59.1f,74.f,90.f};
    static const float hz[]={1,1,1,1,1,.93f,.79f,.46f,.15f,.02f,.01f,0,0,0,0,0,0};
    static const float up[]={0,0,0,0,0,0,0,0,0,.02f,.02f,.29f,.55f,.82f,.94f,.99f,1};
    static const float z[]={-1.5707963f,-.04f,.18f,.72f,1.5707963f};
    const int n=(int)(sizeof rings/sizeof *rings);
    for (int r=0;r<5;r++) {
        float deg=z[r]*57.2957795f;
        int i=0;
        while (i<n-2 && deg>rings[i+1]) i++;
        float t=(deg-rings[i])/(rings[i+1]-rings[i]);
        t=t<0.f?0.f:t>1.f?1.f:t;
        float wh=hz[i]+(hz[i+1]-hz[i])*t,wu=up[i]+(up[i+1]-up[i])*t;
        float wl=1.f-wu-wh;
        sky_ctr_w[r][0]=wu; sky_ctr_w[r][1]=wh; sky_ctr_w[r][2]=wl;
    }
    sky_ctr_weights_ready=true;
}

static void sky_ctr_prepare_stars(void) {
    if (sky_ctr_stars_ready) return;
    u32 size=0;
    const void *p=osk_app_sky_star_mesh(&size);
    if (!p || size<sizeof(OskSkyHeader) || osk_sky_validate(p,size)!=0) return;
    const OskSkyHeader *h=(const OskSkyHeader *)p;
    if (!h->texture_offset || !h->layer_count || h->layer_count>OSK_SKY_MAX_STAR_LAYERS ||
        !h->vertex_count || h->vertex_count>SKY_CTR_STAR_NV ||
        !h->index_count || h->index_count>SKY_CTR_STAR_NI) return;
    const u8 *verts=(const u8 *)p+h->vertex_offset;
    const OskSkyLayer *layers=(const OskSkyLayer *)((const u8 *)p+h->layer_offset);
    for (u32 l=0;l<h->layer_count;l++) {
        const OskSkyLayer *ly=layers+l;
        for (u32 j=0;j<ly->vertex_count;j++) {
            u32 vi=ly->vertex_first+j;
            if (vi>=h->vertex_count || vi>=SKY_CTR_STAR_NV) continue;
            const u8 *src=verts+(size_t)vi*OSK_SKY_VERTEX_STRIDE;
            u16 uv[2];
            memcpy(uv,src+12,sizeof uv);
            float u=model_uv(uv[0])*ly->uv_scale[0]+ly->uv_offset[0];
            float v=model_uv(uv[1])*ly->uv_scale[1]+ly->uv_offset[1];
            sky_ctr->star_uv[vi][0]=u;
            sky_ctr->star_uv[vi][1]=1.f-v; /* maps58 textures are top-first DDS */
            sky_ctr->star_v[vi].rgba[3]=src[19]/255.f;
        }
    }
    memcpy(sky_ctr->star_idx,(const u8 *)p+h->index_offset,(size_t)h->index_count*2u);
    GSPGPU_FlushDataCache(sky_ctr->star_uv,h->vertex_count*2*sizeof(float));
    GSPGPU_FlushDataCache(sky_ctr->star_idx,h->index_count*sizeof(u16));
    sky_ctr_star_payload=p;
    sky_ctr_star_layers=h->layer_count;
    sky_ctr_stars_ready=true;
}

typedef struct { int tex,slot; } SkyQuadRef;
typedef struct { C3D_Tex *tex; float color[3],alpha,scroll[2]; u64 key; } SkyCloudPick;

static bool sky_ctr_add_quad(int slot,const float dir[3],float half_size,float keep,const float color[3],float alpha) {
    if (!sky_ctr || slot<0 || slot>=SKY_CTR_QUADS) return false;
    float h=sqrtf(dir[0]*dir[0]+dir[1]*dir[1]);
    if (h<1e-3f || !(half_size>0.f)) return false;
    const float size=half_size*keep;
    const float rx=dir[1]/h,ry=-dir[0]/h;
    const float ux=-dir[0]*dir[2]/h,uy=-dir[1]*dir[2]/h,uz=h;
    static const int corner[]={0,1,2,2,1,3};
    float cr=color[0]<0.f?0.f:color[0]>1.f?1.f:color[0];
    float cg=color[1]<0.f?0.f:color[1]>1.f?1.f:color[1];
    float cb=color[2]<0.f?0.f:color[2]>1.f?1.f:color[2];
    float ca=alpha<0.f?0.f:alpha>1.f?1.f:alpha;
    for (int k=0;k<6;k++) {
        int c=corner[k];
        float sx=(c&1)?1.f:-1.f, sy=(c&2)?-1.f:1.f;
        float u=(c&1)?1.f:0.f, v=(c&2)?1.f:0.f;
        RwVertex *o=fx->sky+SKY_N+slot*6+k;
        o->xyz[0]=4000.f*(dir[0]+rx*size*sx+ux*size*sy);
        o->xyz[1]=4000.f*(dir[1]+ry*size*sx+uy*size*sy);
        o->xyz[2]=4000.f*(dir[2]+uz*size*sy);
        o->rgba[0]=cr; o->rgba[1]=cg; o->rgba[2]=cb; o->rgba[3]=ca;
        float *uv=fx->sky_uv+2*(SKY_N+slot*6+k);
        uv[0]=u; uv[1]=1.f-v;
    }
    return true;
}

static void sky_ctr_legacy(const OskAppFrame *f) {
    if (sky_ctr_dome_dirty) {
        for (int i=0;i<SKY_N;i++) {
            fx->sky[i].rgba[0]=fx->sky[i].rgba[1]=fx->sky[i].rgba[2]=fx->sky[i].rgba[3]=1.f;
        }
        GSPGPU_FlushDataCache(fx->sky,SKY_N*sizeof(RwVertex));
        sky_ctr_dome_dirty=false;
    }
    C3D_TexBind(0,packed184?&panorama184:&clouds);
    buffers(fx->sky,fx->sky_uv);
    C3D_DrawElements(GPU_TRIANGLES,SKY_INDICES,C3D_UNSIGNED_SHORT,fx->dome);
    const float *s=f->view.sun_dir;
    if (s[2]>0) {
        for (int i=0;i<32;i++) for (int j=0;j<3;j++) {
            float a=(i+j-1)*2*M_PI/32,r=j?128:0;
            RwVertex *v=fx->sky+SKY_N+i*3+j;
            *v=(RwVertex){{0,0,0},{1,.98f,.78f,1}};
            for (int k=0;k<3;k++) v->xyz[k]=3600*s[k]+r*(f->view.view[k]*cosf(a)+f->view.view[4+k]*sinf(a));
        }
        GSPGPU_FlushDataCache(fx->sky+SKY_N,SUN_N*sizeof(RwVertex));
        C3D_TexBind(0,&maps[0].tex);
        C3D_DrawArrays(GPU_TRIANGLES,SKY_N,SUN_N);
    }
}

static void sky_ctr_draw(const OskAppFrame *f,const C3D_Mtx *mvp) {
    sky_ctr_stars_drawn=0;
    const float *p=f->view.cam_pos;
    C3D_Mtx sky=*mvp;
    Mtx_Translate(&sky,p[0],p[1],p[2],true);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&sky);
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    if (!f->view.env_valid || !sky_ctr) {
        sky_ctr_legacy(f);
        C3D_AlphaTest(false,GPU_ALWAYS,0);
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
        C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
        return;
    }

    sky_ctr_prepare_stars();
    if (!sky_ctr_weights_ready) sky_ctr_weights();

    /* 1. Sky dome gradient from the original weather rows (upper, horizon, lower)
     * plus the imagespace sky scale, matching the Skyrim dome weight profile. */
    float ring[5][3];
    const float scale=f->view.sky_color[0][3];
    for (int r=0;r<5;r++) {
        for (int k=0;k<3;k++) {
            float c=f->view.sky_color[0][k]*sky_ctr_w[r][0]+
                    f->view.sky_color[1][k]*sky_ctr_w[r][1]+
                    f->view.sky_color[2][k]*sky_ctr_w[r][2]+scale;
            ring[r][k]=c<0.f?0.f:c>1.f?1.f:c;
        }
        atmosphere185(&f->view,ring[r]);
    }
    for (int rr=0;rr<5;rr++) for (int i=0;i<33;i++) {
        RwVertex *v=fx->sky+rr*33+i;
        v->rgba[0]=ring[rr][0]; v->rgba[1]=ring[rr][1]; v->rgba[2]=ring[rr][2]; v->rgba[3]=1.f;
    }
    GSPGPU_FlushDataCache(fx->sky,SKY_N*sizeof(RwVertex));
    sky_ctr_dome_dirty=true;
    C3D_TexBind(0,&maps[0].tex);
    buffers(fx->sky,fx->sky_uv);
    C3D_DrawElements(GPU_TRIANGLES,SKY_INDICES,C3D_UNSIGNED_SHORT,fx->dome);

    /* Collect the sun/moons/glare billboards and the two cloud layers before
     * recording draws: lookup_map stamps/loads them with this frame's epoch. */
    SkyQuadRef before[3];
    int nbefore=0,slots=0;
    float sun_dir[3]={0,0,0};
    const float *sd=f->view.sun_disc_dir;
    float sl=sqrtf(sd[0]*sd[0]+sd[1]*sd[1]+sd[2]*sd[2]);
    if (sl<1e-5f) { sd=f->view.sun_dir; sl=sqrtf(sd[0]*sd[0]+sd[1]*sd[1]+sd[2]*sd[2]); }
    if (sl>1e-5f) { sun_dir[0]=sd[0]/sl; sun_dir[1]=sd[1]/sl; sun_dir[2]=sd[2]/sl; }
    const bool sun_up=sl>1e-5f && sun_dir[2]>-0.05f;
    float sun_col[3]={0,0,0}, sun_half=f->sky_night.sun.half_size;
    if (sun_up) {
        if (sun_half>0.f) {
            for (int k=0;k<3;k++) sun_col[k]=f->sky_night.sun.color[k];
        } else {
            for (int k=0;k<3;k++) sun_col[k]=f->view.sun_disc[k];
            sun_half=0.55f;
        }
        if (sun_col[0]+sun_col[1]+sun_col[2]>0.005f) {
            int id=lookup_map(sky_map_key(f->sky_night.sun.texture));
            if (id && sky_ctr_add_quad(slots,sun_dir,sun_half,0.84f,sun_col,1.f)) {
                before[nbefore++]=(SkyQuadRef){id,slots}; slots++;
            }
        }
    }
    for (u32 m=0;m<f->sky_night.moon_count && m<2;m++) {
        const OskSkyMoonDraw *mo=&f->sky_night.moons[m];
        if (mo->dir[2]<=0.f || mo->half_size<=0.f) continue;
        int id=lookup_map(sky_map_key(mo->texture));
        if (id && slots<SKY_CTR_QUADS && sky_ctr_add_quad(slots,mo->dir,mo->half_size,1.f,mo->color,1.f)) {
            before[nbefore++]=(SkyQuadRef){id,slots}; slots++;
        }
    }
    int glare_slot=-1,glare_tex=0;
    if (sun_up && slots<SKY_CTR_QUADS) {
        float gc[3]={0,0,0}; float gh=f->sky_night.glare.half_size;
        if (gh>0.f) {
            for (int k=0;k<3;k++) gc[k]=f->sky_night.glare.color[k];
        } else if (f->view.sun_disc[3]>0.01f) {
            for (int k=0;k<3;k++) gc[k]=sun_col[k]*f->view.sun_disc[3];
            gh=sun_half*(600.f/425.f);
        }
        if (gh>0.f && gc[0]+gc[1]+gc[2]>0.005f) {
            int id=lookup_map(sky_map_key(f->sky_night.glare.texture));
            if (id && sky_ctr_add_quad(slots,sun_dir,gh,0.68f,gc,1.f)) {
                glare_tex=id; glare_slot=slots++;
            }
        }
    }
    if (slots>0) {
        GSPGPU_FlushDataCache(fx->sky+SKY_N,(size_t)slots*6*sizeof(RwVertex));
        GSPGPU_FlushDataCache(fx->sky_uv+2*SKY_N,(size_t)slots*6*2*sizeof(float));
    }

    /* Stars: Skyrim's stars.nif dome (stars.osk) with its real textures from
     * maps58, rotated by the original OskFrameView.stars_rot. */
    int star_tex[OSK_SKY_MAX_STAR_LAYERS]={0};
    u32 star_n=0;
    if (sky_ctr_stars_ready && f->sky_night.star_layers) {
        const float *sc=f->sky_night.stars_color;
        if (sc[0]+sc[1]+sc[2]>0.02f) {
            const OskSkyHeader *h=(const OskSkyHeader *)sky_ctr_star_payload;
            const u64 *keys=osk_sky_texture_keys(sky_ctr_star_payload);
            star_n=h->layer_count<f->sky_night.star_layers?h->layer_count:f->sky_night.star_layers;
            if (star_n>OSK_SKY_MAX_STAR_LAYERS) star_n=OSK_SKY_MAX_STAR_LAYERS;
            int any=0;
            for (u32 i=0;i<star_n;i++) {
                star_tex[i]=(keys && keys[i])?lookup_map(keys[i]):0;
                if (star_tex[i]) any=1;
            }
            if (!any) star_n=0;
            if (star_n) {
                const float *R=f->sky_night.stars_rot;
                static const float ident[9]={1,0,0,0,1,0,0,0,1};
                float sum=0.f;
                for (int i=0;i<9;i++) sum+=fabsf(R[i]);
                if (sum<1e-4f) R=ident;
                const u8 *verts=(const u8 *)sky_ctr_star_payload+h->vertex_offset;
                float cr=sc[0]<0.f?0.f:sc[0]>1.f?1.f:sc[0];
                float cg=sc[1]<0.f?0.f:sc[1]>1.f?1.f:sc[1];
                float cb=sc[2]<0.f?0.f:sc[2]>1.f?1.f:sc[2];
                for (u32 i=0;i<h->vertex_count;i++) {
                    const u8 *src=verts+(size_t)i*OSK_SKY_VERTEX_STRIDE;
                    s16 q[3]; memcpy(q,src,sizeof q);
                    float x=R[0]*q[0]+R[1]*q[1]+R[2]*q[2];
                    float y=R[3]*q[0]+R[4]*q[1]+R[5]*q[2];
                    float z=R[6]*q[0]+R[7]*q[1]+R[8]*q[2];
                    float len=sqrtf(x*x+y*y+z*z);
                    float k=len>1e-3f?4000.f/len:0.f;
                    RwVertex *v=sky_ctr->star_v+i;
                    v->xyz[0]=x*k; v->xyz[1]=y*k; v->xyz[2]=z*k;
                    v->rgba[0]=cr; v->rgba[1]=cg; v->rgba[2]=cb; v->rgba[3]=src[19]/255.f;
                }
                GSPGPU_FlushDataCache(sky_ctr->star_v,h->vertex_count*sizeof(RwVertex));
            }
        }
    }

    /* Cloud layers: the weather's most opaque layers, real Skyrim cloud maps
     * from maps58, scrolling by cloud_uv/scroll on the dome. */
    SkyCloudPick cl[2];
    int nc=0;
    for (u32 i=0;i<f->sky_cloud_count && nc<2;i++) {
        const OskSkyCloudDraw *d=&f->sky_clouds[i];
        if (d->layer>=28 || !(d->alpha>0.02f)) continue;
        u64 key=sky_map_key(d->texture);
        if (!key) continue;
        if (nc && cl[0].key==key) continue;
        C3D_Tex *id=cloud_map184(key);
        if (!id) continue;
        cl[nc].tex=id; cl[nc].key=key;
        for (int k=0;k<3;k++) cl[nc].color[k]=d->color[k];
        cl[nc].alpha=d->alpha; cl[nc].scroll[0]=d->scroll[0]; cl[nc].scroll[1]=d->scroll[1];
        nc++;
    }
    if (!nc) {
        static const char *const fb[2]={"textures/sky/skyrimcloudslower01.dds","textures/sky/skyrimcloudshorizon01.dds"};
        for (int i=0;i<2;i++) {
            if (!(f->view.cloud_color[i][3]>0.02f)) continue;
            C3D_Tex *id=cloud_map184(osk_path_key(fb[i]));
            if (!id) continue;
            cl[nc].tex=id; cl[nc].key=osk_path_key(fb[i]);
            for (int k=0;k<3;k++) cl[nc].color[k]=f->view.cloud_color[i][k];
            cl[nc].alpha=f->view.cloud_color[i][3];
            cl[nc].scroll[0]=f->view.cloud_uv[i*2]; cl[nc].scroll[1]=f->view.cloud_uv[i*2+1];
            nc++;
        }
    }
    for (int k=0;k<nc;k++) {
        for (int i=0;i<SKY_N;i++) {
            sky_ctr->cloud_uv[k][i][0]=cloud162[i][0]+cl[k].scroll[0];
            sky_ctr->cloud_uv[k][i][1]=cloud162[i][1]+cl[k].scroll[1];
        }
        GSPGPU_FlushDataCache(sky_ctr->cloud_uv[k],SKY_N*2*sizeof(float));
    }
    if (!sky_ctr_logged) {
        sky_ctr_logged=true;
        OSK_LOGI("CTR91 sky weather colors stars %u cloud layers %d sun %d",sky_ctr_star_layers,nc,nbefore);
        for (int k=0;k<nc;k++) OSK_LOGI("CTR184 cloud %d %ux%u",k,cl[k].tex->width,cl[k].tex->height);
    }

    /* 2. Stars, moons and the sun (additive, before the clouds). */
    if (star_n) {
        const OskSkyHeader *h=(const OskSkyHeader *)sky_ctr_star_payload;
        const OskSkyLayer *layers=(const OskSkyLayer *)((const u8 *)sky_ctr_star_payload+h->layer_offset);
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE,GPU_ONE,GPU_ZERO);
        for (u32 i=0;i<star_n;i++) {
            const OskSkyLayer *ly=layers+i;
            if (!star_tex[i] || !ly->index_count || !ly->vertex_count) continue;
            C3D_TexBind(0,&maps[star_tex[i]].tex);
            buffers(sky_ctr->star_v+ly->vertex_first,&sky_ctr->star_uv[ly->vertex_first][0]);
            C3D_DrawElements(GPU_TRIANGLES,ly->index_count,C3D_UNSIGNED_SHORT,sky_ctr->star_idx+ly->index_first);
            sky_ctr_stars_drawn++;
        }
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    }
    if (nbefore) {
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE,GPU_ONE,GPU_ZERO);
        for (int i=0;i<nbefore;i++) {
            int s=before[i].slot;
            C3D_TexBind(0,&maps[before[i].tex].tex);
            buffers(fx->sky+SKY_N+s*6,fx->sky_uv+2*(SKY_N+s*6));
            C3D_DrawArrays(GPU_TRIANGLES,0,6);
        }
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    }

    /* 3. Scrolling cloud layers, alpha blended over the dome and night sky. */
    if (nc) {
        const float sky_scale=f->view.sky_color[0][3];
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env,C3D_Both,GPU_TEXTURE0,GPU_CONSTANT,0);
        C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
        for (int k=0;k<nc;k++) {
            float rgb[3];
            for (int j=0;j<3;j++) rgb[j]=cl[k].color[j]+sky_scale;
            atmosphere185(&f->view,rgb);
            C3D_TexEnvColor(env,sky_ctr_rgba(rgb[0],rgb[1],rgb[2],cl[k].alpha));
            C3D_DirtyTexEnv(env);
            C3D_TexBind(0,cl[k].tex);
            buffers(fx->sky,&sky_ctr->cloud_uv[k][0][0]);
            C3D_DrawElements(GPU_TRIANGLES,SKY_INDICES,C3D_UNSIGNED_SHORT,fx->dome);
        }
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
        C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    }

    /* 4. The sun's glare over the clouds. */
    if (glare_slot>=0 && glare_tex) {
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE,GPU_ONE,GPU_ZERO);
        C3D_TexBind(0,&maps[glare_tex].tex);
        buffers(fx->sky+SKY_N+glare_slot*6,fx->sky_uv+2*(SKY_N+glare_slot*6));
        C3D_DrawArrays(GPU_TRIANGLES,0,6);
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    }

    C3D_AlphaTest(false,GPU_ALWAYS,0);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
}
#endif
