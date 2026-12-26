// Far exterior layer. The global height field and reference bins are CPU
// data. Only the current region's neighbourhood is expanded into GPU vertices.
#include "horizon.h"
enum {
    HZ_SIDE=80, HZ_ROW=HZ_SIDE+1, HZ_BLOCK=8, HZ_BATCH=512,
    HZ_BINS_X=60, HZ_BINS_Y=47, HZ_BIN_SIZE=8192
};
static HzPoint *hz_points;
static HzRef *hz_refs;
#ifdef HZ_APP
// Keep the true mesh centre alongside the height adjusted for coarse terrain.
static struct HzBridge { float z; u32 last; } *hz_bridge;
#endif
static int *hz_next,hz_heads[HZ_BINS_Y][HZ_BINS_X];
static C3D_Tex hz_atlas[2];
static C3D_Tex hz_colour;
static float *hz_land_uv;
static C3D_FVec hz_fog_eye;
static bool hz_fog_enabled;
static bool hz_textured;
static bool hz_blend;
static HzCrop *hz_crops;
static RwVertex *hz_mesh,*hz_quads;
static float *hz_uv;
static u16 *hz_indices,*hz_faces;
static int hz_region=-1,hz_trees,hz_buildings,hz_triangles;
static RwDraw hz_bounds[HZ_SIDE/HZ_BLOCK][HZ_SIDE/HZ_BLOCK];
#ifdef HZ_APP
static HzDirectory hz_dir;
static FILE *hz_file;
static int hz_page=-1;
static unsigned hz_tile;
#endif

#ifdef HZ_CACHE111
#include "horizon111.inc"
#endif
static void horizon_free(void) {
#ifdef HZ_CACHE111
    hz111.valid=false;
#endif
    hz_region=-1;
    if (hz_colour.data) C3D_TexDelete(&hz_colour);
    if (hz_land_uv) linearFree(hz_land_uv);
    hz_land_uv=NULL;
    free(hz_points); hz_points=NULL;
    free(hz_refs); hz_refs=NULL;
#ifdef HZ_APP
    if (hz_file) fclose(hz_file);
    hz_file=NULL; hz_page=-1; hz_tile=0;
    free(hz_bridge); hz_bridge=NULL;
#endif
    free(hz_next); hz_next=NULL;
    free(hz_crops); hz_crops=NULL;
    if (hz_mesh) linearFree(hz_mesh);
    if (hz_indices) linearFree(hz_indices);
    if (hz_quads) linearFree(hz_quads);
    if (hz_faces) linearFree(hz_faces);
    if (hz_uv) linearFree(hz_uv);
    hz_mesh=hz_quads=NULL; hz_indices=hz_faces=NULL; hz_uv=NULL;
    for (int i=0;i<2;++i) if (hz_atlas[i].data) C3D_TexDelete(hz_atlas+i);
    memset(&hz_atlas,0,sizeof(hz_atlas));
}
#ifdef HZ_APP
#include "horizon_pages.inc"
#endif
static bool horizon_load(void) {
    FILE *f=open_data_file("height26.bin","rb");
    if (!f) return false;
    size_t bytes=HZ_WIDTH*HZ_HEIGHT*sizeof(HzPoint);
    hz_points=malloc(bytes);
    if (!hz_points || fread(hz_points,1,bytes,f)!=bytes) goto fail;
    fclose(f); f=NULL;
    u32 h[3];
    bool compact=false;
#ifdef HZ_APP
    if (hz_open_pages()) {
        compact=true;
        hz_blend=false;
        h[1]=hz_dir.models; h[2]=hz_dir.refs;
        goto geometry;
    }
#endif
    f=open_data_file("oct29.bin","rb");
    hz_blend=f!=NULL;
    if (!f) f=open_data_file("oct27.bin","rb");
    compact=f!=NULL;
    if (!compact) f=open_data_file("oct26.bin","rb");
    if (!f || fread(h,sizeof(h),1,f)!=1 || h[0]!=(hz_blend?0x41325a48:compact?0x38325a48:HZ_MAGIC) || !h[1] ||
        h[1]>(hz_blend?72:HZ_MODELS) || !h[2] || h[2]>250000) goto fail;
    hz_refs=malloc(h[2]*sizeof(HzRef));
    hz_next=malloc(h[2]*sizeof(int));
    if (!hz_refs || !hz_next) goto fail;
    int height=compact && !hz_blend ? HZ_ATLAS/2 : HZ_ATLAS;
    if (compact) {
        u32 count=h[1]*HZ_VIEWS*HZ_VIEWS;
        hz_crops=malloc(count*sizeof(HzCrop));
        if (!hz_crops || fread(hz_crops,sizeof(HzCrop),count,f)!=count) goto fail;
        for (u32 j=0;j<count;++j) {
            HzCrop c=hz_crops[j];
            int tile=j<HZ_LARGE*HZ_VIEWS*HZ_VIEWS?64:HZ_TILE;
            if (c.w<2 || c.h<2 || c.x+c.w>HZ_ATLAS || c.y+c.h>height ||
                c.left+c.w>tile || c.top+c.h>tile) goto fail;
        }
    }
    for (int i=0;i<(compact?1:2);++i) {
        if (!C3D_TexInit(hz_atlas+i,HZ_ATLAS,height,GPU_RGBA4) ||
            fread(hz_atlas[i].data,HZ_ATLAS*height*2,1,f)!=1) goto fail;
        C3D_TexSetFilter(hz_atlas+i,GPU_LINEAR,GPU_LINEAR);
        C3D_TexSetWrap(hz_atlas+i,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
        C3D_TexFlush(hz_atlas+i);
    }
    if (fread(hz_refs,sizeof(HzRef),h[2],f)!=h[2]) goto fail;
#ifdef HZ_APP
    hz_bridge=calloc(h[2],sizeof *hz_bridge);
    if (!hz_bridge) goto fail;
    for (u32 j=0;j<h[2];j++) hz_bridge[j].z=hz_refs[j].z;
#endif
    fclose(f); f=NULL;
    f=open_data_file(hz_blend?"anchors29.bin":"anchors26.bin","rb");
    if (!f) goto fail;
    float heights[256];
    for (u32 start=0;start<h[2];start+=256) {
        u32 count=h[2]-start>256?256:h[2]-start;
        if (fread(heights,sizeof(float),count,f)!=count) goto fail;
        for (u32 i=0;i<count;++i) hz_refs[start+i].z=heights[i];
    }
    fclose(f); f=NULL;
    memset(hz_heads,0xff,sizeof(hz_heads));
    for (u32 i=0;i<h[2];++i) {
        HzRef *r=hz_refs+i;
        if (r->model>=h[1] || !isfinite(r->x+r->y+r->z+r->co+r->si+r->radius) ||
            fabsf(r->x)>500000 || fabsf(r->y)>500000 || r->radius<=0) goto fail;
        int x=(int)floorf(r->x/HZ_BIN_SIZE)-HZ_X0/8;
        int y=(int)floorf(r->y/HZ_BIN_SIZE)-HZ_Y0/8;
        if (x<0 || y<0 || x>=HZ_BINS_X || y>=HZ_BINS_Y) continue;
        hz_next[i]=hz_heads[y][x]; hz_heads[y][x]=i;
    }
#ifdef HZ_APP
geometry: ;
    // App uses a single UV pair, including for the old blended atlas.
    int atlas_kib=hz_file || hz_blend ? 2048 : compact ? 1024 : 4096;
    hz_blend=false;
#else
    int atlas_kib=hz_blend?2048:compact?1024:4096;
#endif
    hz_mesh=linearAlloc(HZ_ROW*HZ_ROW*sizeof(RwVertex));
    hz_land_uv=linearAlloc(HZ_ROW*HZ_ROW*2*sizeof(float));
    hz_indices=linearAlloc(HZ_SIDE*HZ_SIDE*6*sizeof(u16));
    hz_quads=linearAlloc(HZ_BATCH*4*sizeof(RwVertex));
    hz_uv=linearAlloc(HZ_BATCH*(hz_blend?16:8)*sizeof(float));
    hz_faces=linearAlloc(HZ_BATCH*6*sizeof(u16));
    if (!hz_mesh || !hz_land_uv || !hz_indices || !hz_quads || !hz_uv || !hz_faces) goto fail;
    for (int i=0;i<HZ_BATCH;++i) {
        u16 a=i*4,idx[]={a,a+1,a+2,a+2,a+1,a+3};
        memcpy(hz_faces+6*i,idx,sizeof(idx));
    }
    GSPGPU_FlushDataCache(hz_faces,HZ_BATCH*6*sizeof(u16));
    char msg[100];
    snprintf(msg,sizeof(msg),"LAND %dx%d, %lu octahedral models, %lu refs, %d KiB atlas",
             HZ_WIDTH,HZ_HEIGHT,(unsigned long)h[1],(unsigned long)h[2],atlas_kib);
    record(msg,false);
    return true;
fail:
    if (f) fclose(f);
    horizon_free();
    record("Horizon data unavailable",false);
    return false;
}

static void horizon_update(void) {
    const int cx=pack.origin_cx*4+RW_CELLS_X*2,cy=pack.origin_cy*4+RW_CELLS_Y*2;
    const float fog_rgb[]={.74f,.83f,.91f};
    for (int y=0;y<HZ_ROW;++y) for (int x=0;x<HZ_ROW;++x) {
        int dx=x-HZ_SIDE/2,dy=y-HZ_SIDE/2;
        int gx=cx+dx-HZ_X0,gy=cy+dy-HZ_Y0;
        RwVertex *v=hz_mesh+y*HZ_ROW+x;
        v->xyz[0]=(float)((cx+dx)*HZ_GRID);
        v->xyz[1]=(float)((cy+dy)*HZ_GRID);
        if (gx<0 || gy<0 || gx>=HZ_WIDTH || gy>=HZ_HEIGHT) {
            v->xyz[2]=-90000; continue;
        }
        HzPoint p=hz_points[gy*HZ_WIDTH+gx];
        // Bias down to let full LAND win wherever both layers are present.
        v->xyz[2]=p.valid ? 2.f*p.z-100.f : -90000;
        if (hz_textured) {
            // Same two streams and top-first UV convention as near LAND.
            float *uv=hz_land_uv+2*(y*HZ_ROW+x);
            uv[0]=(gx*2+.5f)/1024.f;
            uv[1]=(gy*2+.5f)/1024.f;
#ifdef HZ_APP
            uv[1]=1.f-uv[1];
#endif
            v->rgba[0]=v->rgba[1]=v->rgba[2]=v->rgba[3]=1;
            continue;
        }
        float distance=sqrtf(dx*dx+dy*dy);
        float fade=fminf(.98f,.32f+distance*.017f);
        for (int k=0;k<3;++k) v->rgba[k]=p.rgb[k]*(1-fade)/255.f+fog_rgb[k]*fade;
        v->rgba[3]=1;
    }
    int n=0;
    for (int y=0;y<HZ_SIDE;y+=HZ_BLOCK) for (int x=0;x<HZ_SIDE;x+=HZ_BLOCK) {
        RwDraw *b=&hz_bounds[y/HZ_BLOCK][x/HZ_BLOCK];
        const RwVertex *center=hz_mesh+(y+HZ_BLOCK/2)*HZ_ROW+x+HZ_BLOCK/2;
        b->center[0]=center->xyz[0]; b->center[1]=center->xyz[1];
        float top=-1e6f,bottom=1e6f;
        b->length=n;
        for (int j=y;j<y+HZ_BLOCK;++j) for (int i=x;i<x+HZ_BLOCK;++i) {
            u16 a=j*HZ_ROW+i,c=a+HZ_ROW;
            u16 idx[]={a,a+1,c,c,a+1,c+1};
            float z0=hz_mesh[a].xyz[2],z1=hz_mesh[a+1].xyz[2];
            float z2=hz_mesh[c].xyz[2],z3=hz_mesh[c+1].xyz[2];
            // Heights are finite signed integer samples. Avoid eight libm
            // calls per quad on the first frame across a region boundary.
            if (z0<-80000 || z1<-80000 || z2<-80000 || z3<-80000) continue;
            if (z0<bottom) bottom=z0;
            if (z1<bottom) bottom=z1;
            if (z2<bottom) bottom=z2;
            if (z3<bottom) bottom=z3;
            if (z0>top) top=z0;
            if (z1>top) top=z1;
            if (z2>top) top=z2;
            if (z3>top) top=z3;
            memcpy(hz_indices+n,idx,sizeof(idx)); n+=6;
        }
        b->indices=n-b->length;
        b->center[2]=(top+bottom)*.5f;
        b->radius=sqrtf(33554432.f+(top-bottom)*(top-bottom)*.25f);
    }
    if (hz_textured) GSPGPU_FlushDataCache(hz_land_uv,HZ_ROW*HZ_ROW*2*sizeof(float));
    else GSPGPU_FlushDataCache(hz_mesh,HZ_ROW*HZ_ROW*sizeof(RwVertex));
    GSPGPU_FlushDataCache(hz_indices,n*sizeof(u16));
    hz_region=cur_region;
}

static inline float horizon_visibility(float distance2) {
    // The far projection reserves a different depth interval, so use world
    // distance instead of feeding its depth into the near LAND fog LUT.
#ifdef HZ_APP
    const float half_distance=8000.f;
#else
    const float half_distance=11800.f;
#endif
    return mist?1.f/(1.f+distance2/(half_distance*half_distance)):1.f;
}

static void horizon_card(const HzRef *r,float dx,float dy,float dz,float distance,int slot) {
    // Rotate the sight vector into model space, then fold the upper
    // octahedron's diamond into the square used by the offline atlas.
    float lx=dx*r->co-dy*r->si,ly=dy*r->co+dx*r->si;
    float inv=1.f/(fabsf(lx)+fabsf(ly)+fmaxf(0,dz)+.001f);
    float fx=(1+(lx+ly)*inv)*2,fy=(1+(ly-lx)*inv)*2;
    int ix=(int)(fx+.5f),iy=(int)(fy+.5f);
    int second=0;
    float amount=0;
    if (hz_blend && (ix==0 || ix==4 || iy==0 || iy==4)) {
        // Project onto the perimeter before blending adjacent azimuths.
        // At a corner both edges converge on the same axial image.
        float side=2.f/(fabsf(lx)+fabsf(ly)+.001f);
        bool horizontal=fabsf(lx+ly)<fabsf(ly-lx);
        float pos=2+(horizontal?lx+ly:ly-lx)*side;
        int start=pos>=4 ? 3 : pos<0 ? 0 : (int)pos;
        if (horizontal) { ix=start; iy=ly>lx?4:0; second=1; }
        else { iy=start; ix=lx+ly>0?4:0; second=HZ_VIEWS; }
        amount=pos-start;
        amount=amount*amount*(3-2*amount);
    }
    int tile=r->model<HZ_LARGE?64:HZ_TILE,cols=r->model<HZ_LARGE?3:HZ_COLUMNS;
#ifdef HZ_APP
    if (hz_tile) tile=hz_tile;
#endif
    HzCrop rect=hz_crops ? hz_crops[(r->model*HZ_VIEWS+iy)*HZ_VIEWS+ix] :
        (HzCrop){(r->model%cols*HZ_VIEWS+ix)*tile,(r->model/cols*HZ_VIEWS+iy)*tile,0,0,tile,tile};
    // Keep the original texel-centre mapping. Trim the corresponding part
    // of the quad rather than stretching the cropped silhouette to fit.
    float extent=r->radius;
#ifdef HZ_APP
    // HZ94 stores the true mesh sphere; its image has a transparent rim.
    if (hz_tile) extent*=(tile-1.f)/(tile-2.f);
#endif
    float step=2.f*extent/(tile-1);
    float rx=-dy/distance,ry=dx/distance;
    float slope=fmaxf(0,dz)/distance,up=1.f/sqrtf(1+slope*slope);
    float visibility=mist ? .94f*horizon_visibility(distance*distance+dz*dz) : 1;
    for (int j=0;j<4;++j) {
        int sx=(j&1)?rect.w-1:0,sy=(j&2)?rect.h-1:0;
        float a=(rect.left+sx)*step-extent,b=extent-(rect.top+sy)*step;
        RwVertex *p=hz_quads+slot*4+j;
        p->xyz[0]=r->x+rx*a-ry*slope*up*b;
        p->xyz[1]=r->y+ry*a+rx*slope*up*b;
        p->xyz[2]=r->z+up*b;
        p->rgba[0]=p->rgba[1]=p->rgba[2]=hz_blend?visibility:1;
        p->rgba[3]=hz_blend?amount:visibility;
        float *uv=hz_uv+(slot*4+j)*(hz_blend?4:2);
        uv[0]=(rect.x+sx+.5f)/HZ_ATLAS;
        uv[1]=1-(rect.y+sy+.5f)/hz_atlas[0].height;
        if (hz_blend) {
            HzCrop next=hz_crops[(r->model*HZ_VIEWS+iy)*HZ_VIEWS+ix+second];
            uv[2]=(next.x+sx+.5f)/HZ_ATLAS;
            uv[3]=1-(next.y+sy+.5f)/HZ_ATLAS;
        }
    }
}

static void horizon_fog(C3D_FVec eye) {
    // Cache the old ridge shader's visibility between half-grid camera steps.
    hz_fog_eye=eye;
    hz_fog_enabled=mist;
    for (int i=0;i<HZ_ROW*HZ_ROW;++i) {
        RwVertex *v=hz_mesh+i;
        float dx=v->xyz[0]-eye.x,dy=v->xyz[1]-eye.y,dz=v->xyz[2]-eye.z;
        v->rgba[3]=horizon_visibility(dx*dx+dy*dy+dz*dz);
    }
    GSPGPU_FlushDataCache(hz_mesh,HZ_ROW*HZ_ROW*sizeof(RwVertex));
}

static void draw_horizon(const Camera *cam,bool maps,bool draw_cards) {
    if (!hz_points) return;
    bool textured=maps && use_maps && hz_colour.data;
    bool rebuild=hz_region!=cur_region || hz_textured!=textured;
    if (rebuild) {
        hz_textured=textured;
        horizon_update();
    }
    // Same view and FOV as near geometry, but reserve only the far end of
    // the reversed depth range so the coarse mesh cannot slice through LAND.
    C3D_Mtx proj,view,far_matrix;
#ifdef HZ_APP
    Mtx_PerspTilt(&proj,cam->fov,C3D_AspectRatioTop,.5f,60000,false);
    view=cam->view;
#else
    Mtx_PerspTilt(&proj,C3D_AngleFromDegrees(65),C3D_AspectRatioTop,.5f,60000,false);
    Mtx_LookAt(&view,cam->eye,FVec3_Add(cam->eye,FVec3_Scale(cam->forward,256)),cam->up,false);
#endif
    Mtx_Multiply(&far_matrix,&proj,&view);
    bind_program(textured?&surface:&solid,&far_matrix);
    if (textured) {
        C3D_FVec delta=FVec3_Subtract(cam->eye,hz_fog_eye);
        if (rebuild || mist!=hz_fog_enabled || (mist && FVec3_Dot(delta,delta)>512.f*512.f))
            horizon_fog(cam->eye);
        C3D_TexBind(0,&hz_colour);
        C3D_TexEnv *base=C3D_GetTexEnv(0);
#ifdef HZ_APP
        C3D_TexEnvInit(base);
        C3D_TexEnvSrc(base,C3D_Alpha,GPU_TEXTURE0,0,0);
        C3D_TexEnvFunc(base,C3D_Alpha,GPU_REPLACE);
#endif
        // RGB = ridge * visibility + LAND fog colour * (1 - visibility).
        C3D_TexEnvSrc(base,C3D_RGB,GPU_TEXTURE0,GPU_CONSTANT,GPU_PRIMARY_COLOR);
        C3D_TexEnvOpRgb(base,GPU_TEVOP_RGB_SRC_COLOR,GPU_TEVOP_RGB_SRC_COLOR,GPU_TEVOP_RGB_SRC_ALPHA);
        C3D_TexEnvFunc(base,C3D_RGB,GPU_INTERPOLATE);
#ifndef HORIZON_FOG_COLOR
#define HORIZON_FOG_COLOR 0xffe3cbae
#endif
        C3D_TexEnvColor(base,HORIZON_FOG_COLOR);
    }
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    C3D_FogGasMode(GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    buffers(hz_mesh,textured?hz_land_uv:NULL);
    hz_trees=hz_buildings=hz_triangles=0;
    for (int y=0;y<HZ_SIDE/HZ_BLOCK;++y) for (int x=0;x<HZ_SIDE/HZ_BLOCK;++x) {
        RwDraw *b=&hz_bounds[y][x];
        if (!b->indices || !visible(cam,b,38000)) continue;
        C3D_DrawElements(GPU_TRIANGLES,b->indices,C3D_UNSIGNED_SHORT,hz_indices+b->length);
        ++calls; hz_triangles+=b->indices/3;
    }
    triangles+=hz_triangles;
    if (textured) {
        C3D_TexEnv *env=C3D_GetTexEnv(0);
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
        C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    }
    if (!use_maps || !draw_cards) return;
#ifdef HZ_APP
    if (hz_file && !hz_stream(cam->eye.x,cam->eye.y)) return;
#endif
    int bx=(int)floorf(cam->eye.x/HZ_BIN_SIZE)-HZ_X0/8;
    int by=(int)floorf(cam->eye.y/HZ_BIN_SIZE)-HZ_Y0/8;
#ifdef HZ_CACHE111
    bool cached111=horizon111 && hz_candidates111(cam->eye.x,cam->eye.y,bx,by);
#endif
    int n=0,large=0;
    for (int ring=0;ring<=3 && n<HZ_BATCH;++ring)
    for (int j=by-ring;j<=by+ring;++j) for (int i=bx-ring;i<=bx+ring;++i) {
        if (i<0 || j<0 || i>=HZ_BINS_X || j>=HZ_BINS_Y ||
            (abs(i-bx)!=ring && abs(j-by)!=ring)) continue;
#ifdef HZ_CACHE111
        unsigned b111=(j-by+3)*7+i-bx+3;
        unsigned at111=cached111?hz111.first[b111]:0;
        unsigned end111=cached111?hz111.first[b111+1]:0;
        for (int k=cached111?(at111<end111?(int)hz111.refs[at111++]:-1):hz_heads[j][i];
             k>=0 && n<HZ_BATCH;
             k=cached111?(at111<end111?(int)hz111.refs[at111++]:-1):hz_next[k]) {
#else
        for (int k=hz_heads[j][i];k>=0 && n<HZ_BATCH;k=hz_next[k]) {
#endif
            const HzRef *r=hz_refs+k;
            float dx=cam->eye.x-r->x,dy=cam->eye.y-r->y,dz=cam->eye.z-r->z;
            float d2=dx*dx+dy*dy;
#ifdef HZ_APP
            if (d2>(float)HZ94_RANGE*HZ94_RANGE || d2<1.f) continue;
            // Use the unpadded sphere, so changing page resolution doesn't
            // change bands. Keep small silhouettes out of the distant batch.
            float radius=hz_tile?r->radius:r->radius*(r->model<HZ_LARGE?62.f/64:30.f/32);
            // Tiny props and shrubs only appear as real meshes. Keep the
            // remaining silhouettes distant and limit their angular size.
            if (radius<160.f || d2<2800.f*2800.f || d2<16.f*radius*radius) continue;
            if (hz_tile && ((radius<160 && d2>8000.f*8000.f) ||
                            (radius<300 && d2>11000.f*11000.f) ||
                            (radius<480 && d2>16000.f*16000.f))) continue;
            bool near_card=d2<11000.f*11000.f;
            HzRef adjusted;
            struct HzBridge *bridge=hz_bridge+k;
            if (near_card) {
                adjusted=*r;
                float t=fmaxf(0.f,(d2-8000.f*8000.f)/(11000.f*11000.f-8000.f*8000.f));
                adjusted.z=bridge->z+(r->z-bridge->z)*t;
                r=&adjusted;
                dz=cam->eye.z-r->z;
            }
            RwDraw bounds={.center={r->x,r->y,r->z},.radius=r->radius};
            if (!visible(cam,&bounds,HZ94_RANGE)) continue;
            // Only a mesh that survived the current frame's geometry budget
            // can hide its card. Large buildings can extend beyond 11000.
            bool present=lod_present(r->x,r->y,bridge->z,radius);
            if (bridge->last && (bridge->last>>1)==epoch-1 && (bridge->last&1)!=present) {
                if (present) lod_to3d++; else lod_to2d++;
            }
            bridge->last=(epoch<<1)|present;
            if (present) { lod_matched++; continue; }
            if (d2<(5800+r->radius)*(5800+r->radius)) lod_fallback++;
            int slot=(hz_crops?near_card:r->model>=HZ_LARGE)?HZ_BATCH-1-(n-large):large++;
#else
            // A card across the boundary is still a distant LOD. Reject
            // magnified sprites even if their origin is in another region.
            float min_dist=fmaxf(3000.f,r->radius*(r->model<HZ_LARGE?3.5f:5.f));
            if (d2>21000.f*21000.f || d2<min_dist*min_dist) continue;
            if (r->x>=rw_origin_x && r->x<rw_origin_x+RW_COLS*RW_SIDE &&
                r->y>=rw_origin_y && r->y<rw_origin_y+RW_ROWS*RW_SIDE &&
                d2<(5800+r->radius)*(5800+r->radius)) continue;
            RwDraw box={.center={r->x,r->y,r->z},.radius=r->radius};
            if (!visible(cam,&box,21000)) continue;
            int slot=hz_crops || r->model<HZ_LARGE ? large++ : HZ_BATCH-1-(n-large);
#endif
            horizon_card(r,dx,dy,dz,sqrtf(d2),slot);
            ++n;
            if (r->tree) ++hz_trees; else ++hz_buildings;
        }
    }
    if (!n) return;
    bind_program(hz_blend?&cards:&mapped,&far_matrix);
    // Blend RGB towards haze, not towards arbitrary geometry behind a tree.
    // Keep texture alpha separate for the cutout and correct depth writes.
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    if (hz_blend) {
        C3D_TexBind(1,hz_atlas);
        C3D_TexEnvSrc(env,C3D_Both,GPU_TEXTURE1,GPU_TEXTURE0,GPU_PRIMARY_COLOR);
        C3D_TexEnvOpRgb(env,GPU_TEVOP_RGB_SRC_COLOR,GPU_TEVOP_RGB_SRC_COLOR,GPU_TEVOP_RGB_SRC_ALPHA);
        C3D_TexEnvFunc(env,C3D_Both,GPU_INTERPOLATE);
        env=C3D_GetTexEnv(1);
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env,C3D_RGB,GPU_PREVIOUS,GPU_CONSTANT,GPU_PRIMARY_COLOR);
    } else {
        C3D_TexEnvSrc(env,C3D_RGB,GPU_TEXTURE0,GPU_CONSTANT,GPU_PRIMARY_COLOR);
        C3D_TexEnvOpRgb(env,GPU_TEVOP_RGB_SRC_COLOR,GPU_TEVOP_RGB_SRC_COLOR,GPU_TEVOP_RGB_SRC_ALPHA);
        C3D_TexEnvSrc(env,C3D_Alpha,GPU_TEXTURE0,0,0);
        C3D_TexEnvFunc(env,C3D_Alpha,GPU_REPLACE);
    }
    C3D_TexEnvFunc(env,C3D_RGB,GPU_INTERPOLATE);
    C3D_TexEnvColor(env,HORIZON_FOG_COLOR);
    C3D_AlphaTest(true,GPU_GREATER,96);
    for (int i=0;i<2;++i) {
        int count=i?n-large:large,offset=i?HZ_BATCH-count:0;
        if (!count) continue;
        RwVertex *verts=hz_quads+offset*4;
        int stride=hz_blend?16:8;
        float *uv=hz_uv+offset*stride;
        GSPGPU_FlushDataCache(verts,count*4*sizeof(RwVertex));
        GSPGPU_FlushDataCache(uv,count*stride*sizeof(float));
#ifdef HZ_APP
        // Mid-range cards need LAND depth, not the compressed far depth.
        if (i && hz_crops) bind_program(&mapped,cam->near_matrix);
        C3D_TexBind(0,hz_atlas+(hz_crops?0:i));
#else
        C3D_TexBind(0,hz_atlas+i);
#endif
        buffers(verts,uv);
        C3D_DrawElements(GPU_TRIANGLES,count*6,C3D_UNSIGNED_SHORT,hz_faces);
        ++calls; triangles+=count*2;
    }
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    if (hz_blend) C3D_TexEnvInit(C3D_GetTexEnv(1));
#ifdef HZ_APP
    C3D_TexEnv *done=C3D_GetTexEnv(0);
    C3D_TexEnvInit(done);
    C3D_TexEnvSrc(done,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(done,C3D_Both,GPU_MODULATE);
#endif
}
