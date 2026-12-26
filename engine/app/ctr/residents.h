#ifndef OSK_CTR_RESIDENTS_H
#define OSK_CTR_RESIDENTS_H

#include <3ds.h>
#include <citro3d.h>
#include <malloc.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app/app.h"
#include "actor/actor.h"
#include "anim/anim.h"
#include "gfx/ctr/npc.h"
#include "gfx/ctr/river.h"

/* Test 37's actors31.bin is an NCP2 wrapper around the NCP1 payload.  The
 * converter writes nine detailed models followed by their nine distant LODs.
 * Keep the payload on the CPU heap: the file also contains about 4.84 MiB of
 * textures, and putting the whole file in linear memory would exceed the
 * resident budget before any skinning storage is allocated. */
enum {
    RESIDENT_MODEL_COUNT = 18,
    RESIDENT_LOD_COUNT = 9,
    RESIDENT_ACTOR_SLOTS = 64,
    RESIDENT_MAX_ACTORS = 4,       /* Test 37's per-frame actor limit. */
    RESIDENT_MAX_BATCHES = 64,
    RESIDENT_GPU_DRAWS = RESIDENT_MAX_ACTORS*RESIDENT_MAX_BATCHES,
    RESIDENT_LINEAR_CAP = 7u<<20,
    RESIDENT_GPU_ARENA_MAX = 1536u<<10,
    RESIDENT_GPU_ARENA_MIN = 256u<<10,
    RESIDENT_PACK_MAX = 16u<<20
};

typedef struct {
    const NpcModel *desc;
    const NpcPalette *palette;
    const NpcBatch *batches;
    const NpcVert *verts;
    const float *uvs;
    const u16 *indices;
    size_t gpu_bytes;
} ResidentView;

typedef struct {
    u8 *data;
    size_t size;
    u32 model_count,rig_count,map_count;
    ResidentView views[RW_NPC_MAX];
    C3D_Tex maps[RW_NPC_MAPS];
    OskAnimSkeleton skels[RW_NPC_RIGS];
    OskAnimClip idles[RW_NPC_RIGS],walks[RW_NPC_RIGS];
    bool rig_ok[RW_NPC_RIGS];
    void *gpu;
    size_t gpu_size,gpu_used,linear_bytes;
    float clock;
    bool ok;
} ResidentState;

typedef struct {
    RwVertex *verts;
    float *uvs;
    u16 *indices;
    u32 count;
    u16 texture,cutoff;
} ResidentGpuDraw;

typedef struct {
    u32 slot,ref,model;
    float dist2;
} ResidentCandidate;

typedef struct {
    u32 ref,npc;
    u8 model;
} ResidentRef;

/* NpcModel.reserved is zero in this pack; the reference assignment is the
 * order in tools/oskc/ctr_npc.inc, not an index inferred from actor slots.
 * ref is the placed ACHR and npc is the NPC_ used by the FaceGen converter. */
static const ResidentRef resident_refs[RESIDENT_LOD_COUNT]={
    {0x13482u,0x13475u,0}, /* Alvor */
    {0x2bf9eu,0x2bf9du,1}, /* Ralof */
    {0x13491u,0x1347fu,2}, /* Sven */
    {0x1348cu,0x13480u,3}, /* Faendal */
    {0x13488u,0x1347bu,4}, /* Camilla */
    {0x13489u,0x1347cu,5}, /* Gerdur */
    {0x13486u,0x13479u,6}, /* Orgnar */
    {0x13485u,0x13478u,7}, /* Delphine */
    {0x13487u,0x1347au,8}  /* Lucan */
};

static ResidentState resident_state;
static bool resident_skip; /* Test 92: general skinned actors replace this table */
static ResidentGpuDraw resident_gpu_draws[RESIDENT_GPU_DRAWS];
static unsigned resident_gpu_draw_count;
static OskAnimPose resident_pose_scratch;
static OskAnimMat34 resident_bones[OSK_ANIM_MAX_BONES];
static float resident_pm[256][12];

/* Cumulative number of live actors submitted, not the number of batches. */
unsigned resident_draws;
static unsigned resident_live;

static size_t resident_align16(size_t n) {
    return (n+15u)&~(size_t)15u;
}

static bool resident_range(size_t offset,size_t bytes,size_t size) {
    return offset<=size && bytes<=size-offset;
}

static void resident_mat_mul(const float a[12],const float b[12],float o[12]) {
    for (int r=0;r<3;++r) for (int c=0;c<4;++c)
        o[r*4+c]=a[r*4]*b[c]+a[r*4+1]*b[4+c]+a[r*4+2]*b[8+c]+
                 (c==3?a[r*4+3]:0.f);
}

static int resident_model_for(const OskActorInfo *a) {
    /* Prefer the placed ref, then accept the converter's NPC_ id as well.
     * The latter also covers a differently placed instance of the same NPC. */
    for (unsigned i=0;i<RESIDENT_LOD_COUNT;++i)
        if (a->ref_id==resident_refs[i].ref) return resident_refs[i].model;
    for (unsigned i=0;i<RESIDENT_LOD_COUNT;++i)
        if (a->ref_id==resident_refs[i].npc || a->npc_id==resident_refs[i].npc)
            return resident_refs[i].model;
    return -1;
}

static void resident_release(void) {
    for (u32 i=0;i<resident_state.map_count;++i)
        C3D_TexDelete(&resident_state.maps[i]);
    if (resident_state.gpu) linearFree(resident_state.gpu);
    free(resident_state.data);
    memset(&resident_state,0,sizeof resident_state);
    resident_gpu_draw_count=0;
}

static bool resident_texture_desc(const u32 desc[3],size_t *bytes) {
    u32 w=desc[0],h=desc[1];
    if (w<8 || h<8 || w>256 || h>256 || (w&(w-1)) || (h&(h-1)) || desc[2]>1)
        return false;
    *bytes=(size_t)w*h*2;
    return true;
}

/* Measure exactly the three aligned linear ranges emitted for each batch. */
static bool resident_measure(const ResidentView *v,size_t *result) {
    size_t n=0;
    for (u32 i=0;i<v->desc->batch_count;++i) {
        const NpcBatch *b=&v->batches[i];
        if (!b->vcount || !b->icount) continue;
        n=resident_align16(n)+ (size_t)b->vcount*sizeof(RwVertex);
        n=resident_align16(n)+ (size_t)b->vcount*2*sizeof(float);
        n=resident_align16(n)+ (size_t)b->icount*sizeof(u16);
    }
    *result=n;
    return true;
}

static bool resident_parse_models(u32 texture_count) {
    const NpcHeader *h=(const NpcHeader *)resident_state.data;
    if (h->magic!=RW_NPC_MAGIC || h->rig_count!=RW_NPC_RIGS ||
        h->model_count!=RESIDENT_MODEL_COUNT || h->model_count>RW_NPC_MAX ||
        h->models_off<sizeof(NpcHeader) || h->models_off%4 ||
        h->models_off>resident_state.size) return false;
    resident_state.rig_count=h->rig_count;
    resident_state.model_count=h->model_count;
    for (u32 ri=0;ri<h->rig_count;++ri) {
        const NpcRigHeader *r=&h->rig[ri];
        if (r->skel_off%4 || r->idle_off%4 || r->walk_off%4 ||
            !resident_range(r->skel_off,r->skel_size,resident_state.size) ||
            !resident_range(r->idle_off,r->idle_size,resident_state.size) ||
            !resident_range(r->walk_off,r->walk_size,resident_state.size) ||
            !r->skel_size || !r->idle_size || !r->walk_size) return false;
        if (osk_anim_skeleton_bind(&resident_state.skels[ri],resident_state.data+r->skel_off,
                                   r->skel_size,0)!=OSK_OK ||
            resident_state.skels[ri].bone_count>OSK_ANIM_MAX_BONES ||
            osk_anim_clip_bind(&resident_state.idles[ri],resident_state.data+r->idle_off,
                               r->idle_size)!=OSK_OK ||
            osk_anim_clip_bind(&resident_state.walks[ri],resident_state.data+r->walk_off,
                               r->walk_size)!=OSK_OK ||
            !osk_anim_clip_matches(&resident_state.idles[ri],&resident_state.skels[ri],
                                   &resident_state.skels[ri]) ||
            !osk_anim_clip_matches(&resident_state.walks[ri],&resident_state.skels[ri],
                                   &resident_state.skels[ri])) return false;
        resident_state.rig_ok[ri]=true;
    }

    size_t p=h->models_off;
    for (u32 mi=0;mi<h->model_count;++mi) {
        ResidentView *v=&resident_state.views[mi];
        if (!resident_range(p,sizeof(NpcModel),resident_state.size)) return false;
        v->desc=(const NpcModel *)(resident_state.data+p);
        p+=sizeof(NpcModel);
        u32 rig=v->desc->rig;
        if (rig>=h->rig_count || !resident_state.rig_ok[rig] ||
            !v->desc->palette_count || v->desc->palette_count>256 ||
            !v->desc->batch_count || v->desc->batch_count>RESIDENT_MAX_BATCHES ||
            !v->desc->vertex_count || v->desc->vertex_count>100000 ||
            !v->desc->index_count || v->desc->index_count>600000 ||
            v->desc->index_count%3) return false;

        size_t bytes=(size_t)v->desc->palette_count*sizeof(NpcPalette);
        if (!resident_range(p,bytes,resident_state.size)) return false;
        v->palette=(const NpcPalette *)(resident_state.data+p);
        p+=bytes;
        for (u32 i=0;i<v->desc->palette_count;++i)
            if (v->palette[i].bone>=resident_state.skels[rig].bone_count ||
                v->palette[i].bone>=OSK_ANIM_MAX_BONES) return false;

        bytes=(size_t)v->desc->batch_count*sizeof(NpcBatch);
        if (!resident_range(p,bytes,resident_state.size)) return false;
        v->batches=(const NpcBatch *)(resident_state.data+p);
        p+=bytes;
        bytes=(size_t)v->desc->vertex_count*sizeof(NpcVert);
        if (!resident_range(p,bytes,resident_state.size)) return false;
        v->verts=(const NpcVert *)(resident_state.data+p);
        p+=bytes;
        bytes=(size_t)v->desc->vertex_count*2*sizeof(float);
        if (!resident_range(p,bytes,resident_state.size)) return false;
        float *uv=(float *)(resident_state.data+p);
        for (size_t j=1;j<bytes/sizeof(float);j+=2) uv[j]=1.f-uv[j];
        v->uvs=uv;
        p+=bytes;
        bytes=(size_t)v->desc->index_count*sizeof(u16);
        if (!resident_range(p,bytes,resident_state.size)) return false;
        v->indices=(const u16 *)(resident_state.data+p);
        p+=bytes;

        for (u32 bi=0;bi<v->desc->batch_count;++bi) {
            const NpcBatch *b=&v->batches[bi];
            if (b->texture>=texture_count || b->cutoff>255 ||
                b->vstart>v->desc->vertex_count ||
                b->vcount>v->desc->vertex_count-b->vstart ||
                b->istart>v->desc->index_count ||
                b->icount>v->desc->index_count-b->istart ||
                b->icount%3 || (b->icount && !b->vcount)) return false;
            for (u32 k=0;k<b->icount;++k)
                if (v->indices[b->istart+k]>=b->vcount) return false;
        }
        if (!resident_measure(v,&v->gpu_bytes)) return false;
        size_t pad=(16-(p&15))&15;
        if (!resident_range(p,pad,resident_state.size)) return false;
        p+=pad; /* The converter aligns relative to the NCP1 payload. */
    }
    return p==resident_state.size;
}

static bool residents_init(void) {
    resident_release();
    resident_draws=0;
    if (resident_skip) return true;
    FILE *fp=fopen("sdmc:/3ds/OpenSK58/actors31.bin","rb");
    if (!fp) return false;
    bool ok=false;
    u32 outer[3];
    long file_size=-1;
    size_t texture_bytes=0;
    if (fread(outer,sizeof outer,1,fp)!=1 || outer[0]!=RW_NPC_FACE ||
        outer[1]<(u32)sizeof(NpcHeader) || outer[1]>RESIDENT_PACK_MAX ||
        !outer[2] || outer[2]>RW_NPC_MAPS) goto done;
    if (fseek(fp,0,SEEK_END) || (file_size=ftell(fp))<0 ||
        file_size<(long)(sizeof outer+outer[1]) ||
        fseek(fp,(long)sizeof outer,SEEK_SET)) goto done;
    resident_state.size=outer[1];
    resident_state.data=(u8 *)malloc(resident_state.size);
    if (!resident_state.data ||
        fread(resident_state.data,1,resident_state.size,fp)!=resident_state.size ||
        !resident_parse_models(outer[2])) goto done;

    /* Preflight the texture stream before allocating any linear memory. */
    long texture_off=(long)(sizeof outer+resident_state.size);
    if (fseek(fp,texture_off,SEEK_SET)) goto done;
    for (u32 i=0;i<outer[2];++i) {
        u32 desc[3];
        size_t bytes;
        if (fread(desc,sizeof desc,1,fp)!=1 || !resident_texture_desc(desc,&bytes) ||
            bytes>RESIDENT_LINEAR_CAP || texture_bytes>RESIDENT_LINEAR_CAP-bytes)
            goto done;
        texture_bytes+=bytes;
        long at=ftell(fp);
        if (at<0 || at>file_size || (unsigned long)bytes>(unsigned long)(file_size-at) ||
            fseek(fp,(long)bytes,SEEK_CUR)) goto done;
    }
    if (ftell(fp)!=file_size || texture_bytes>RESIDENT_LINEAR_CAP-RESIDENT_GPU_ARENA_MIN)
        goto done;
    size_t arena=RESIDENT_GPU_ARENA_MAX;
    if (arena>RESIDENT_LINEAR_CAP-texture_bytes) arena=RESIDENT_LINEAR_CAP-texture_bytes;
    arena&=~(size_t)127;
    if (arena<RESIDENT_GPU_ARENA_MIN) goto done;
    resident_state.gpu_size=arena;
    resident_state.linear_bytes=texture_bytes+arena;
    resident_state.gpu=linearMemAlign(arena,128);
    if (!resident_state.gpu || fseek(fp,texture_off,SEEK_SET)) goto done;

    for (u32 i=0;i<outer[2];++i) {
        u32 desc[3];
        size_t bytes;
        if (fread(desc,sizeof desc,1,fp)!=1 || !resident_texture_desc(desc,&bytes)) goto done;
        C3D_Tex *t=&resident_state.maps[i];
        if (!C3D_TexInit(t,desc[0],desc[1],desc[2]?GPU_RGB565:GPU_RGBA4) || !t->data)
            goto done;
        resident_state.map_count=i+1;
        if (fread(t->data,1,bytes,fp)!=bytes) goto done;
        C3D_TexSetFilter(t,GPU_LINEAR,GPU_LINEAR);
        C3D_TexSetWrap(t,GPU_REPEAT,GPU_REPEAT);
        C3D_TexFlush(t);
    }
    resident_state.ok=true;
    ok=true;

done:
    fclose(fp);
    if (!ok) resident_release();
    return ok;
}

static float resident_scale(const OskActorInfo *a) {
    return isfinite(a->scale) && a->scale>0.f?a->scale:1.f;
}

/* Use the live pose when its skeleton is the exact rig used by the converter.
 * Otherwise use the pack's own idle/walk rig; no actor is manufactured here. */
static bool resident_make_pose(const OskActorInfo *a,const ResidentView *v) {
    u32 rig=v->desc->rig;
    const char *want=rig?
        "meshes/actors/character/character assets female/skeleton_female.hkx":
        "meshes/actors/character/character assets/skeleton.hkx";
    bool live=a->model && a->skeleton && !strcmp(a->skeleton,want) &&
              a->bone_count==resident_state.skels[rig].bone_count;
    if (live) {
        for (u32 i=0;i<v->desc->palette_count;++i)
            if (v->palette[i].bone>=a->bone_count) { live=false; break; }
    }
    if (live) {
        for (u32 i=0;i<v->desc->palette_count;++i) {
            if (!i) ++resident_live;
            u32 bone=v->palette[i].bone;
            resident_mat_mul(a->model+bone*12,v->palette[i].inv_bind,resident_pm[i]);
        }
        return true;
    }
    if (rig>=resident_state.rig_count || !resident_state.rig_ok[rig]) return false;
    const OskAnimClip *clip=(a->mode==1 || a->mode==3 || a->speed>1.f)?
                            &resident_state.walks[rig]:&resident_state.idles[rig];
    float t=isfinite(resident_state.clock)?resident_state.clock:0.f;
    t+=(float)(a->ref_id&255u)*.17f;
    osk_anim_pose_bind(&resident_state.skels[rig],&resident_pose_scratch);
    osk_anim_sample(clip,osk_anim_time(clip,t,1),&resident_pose_scratch);
    osk_anim_model_matrices(&resident_state.skels[rig],&resident_pose_scratch,resident_bones);
    for (u32 i=0;i<v->desc->palette_count;++i) {
        u32 bone=v->palette[i].bone;
        if (bone>=resident_state.skels[rig].bone_count) return false;
        resident_mat_mul(resident_bones[bone],v->palette[i].inv_bind,resident_pm[i]);
    }
    return true;
}

/* Copy and skin one model into the current linear arena.  The caller has
 * already checked v->gpu_bytes, so all pointers passed to Citro3D are linear. */
static bool resident_skin(const OskActorInfo *a,const ResidentView *v,size_t base) {
    u8 *gpu=(u8 *)resident_state.gpu;
    size_t p=base;
    unsigned first=resident_gpu_draw_count;
    float scale=resident_scale(a);
    float c=cosf(a->heading)*scale,s=sinf(a->heading)*scale;
    const float pos0=a->pos[0],pos1=a->pos[1],pos2=a->pos[2];
    const u32 pal=v->desc->palette_count;
    /* Fold the actor's world rotation and scale into the palette once per
     * actor instead of applying them to every vertex: a linear map distributes
     * over the weighted blend whatever the weight totals, so the loop below is
     * the same maths and only adds the position per vertex.  The translation
     * stays per vertex so vertices with skipped influences keep it in full.
     * resident_pm holds this actor's matrices alone; resident_make_pose
     * refilled them. */
    {
        float rot[12]={c,s,0.f,0.f, -s,c,0.f,0.f, 0.f,0.f,scale,0.f};
        for (u32 i=0;i<pal;++i) {
            float t[12];
            resident_mat_mul(rot,resident_pm[i],t);
            memcpy(resident_pm[i],t,sizeof t);
        }
    }
    for (u32 bi=0;bi<v->desc->batch_count;++bi) {
        const NpcBatch *b=&v->batches[bi];
        if (!b->vcount || !b->icount) continue;
        size_t vb=(size_t)b->vcount*sizeof(RwVertex);
        size_t ub=(size_t)b->vcount*2*sizeof(float);
        size_t ib=(size_t)b->icount*sizeof(u16);
        p=resident_align16(p);
        if (p>resident_state.gpu_size || vb>resident_state.gpu_size-p) goto fail;
        RwVertex *out=(RwVertex *)(gpu+p);
        const NpcVert *src=v->verts+b->vstart;
        for (u32 j=0;j<b->vcount;++j) {
            const NpcVert *nv=&src[j];
            const float vx=nv->xyz[0],vy=nv->xyz[1],vz=nv->xyz[2];
            float px=0,py=0,pz=0;
            bool any=false;
            for (int k=0;k<4;++k) {
                u32 w=nv->weight[k],bone=nv->bone[k];
                if (!w || bone>=pal) continue;
                const float *m=resident_pm[bone];
                float wf=(float)w*(1.f/255.f);
                px+=wf*(m[0]*vx+m[1]*vy+m[2]*vz+m[3]);
                py+=wf*(m[4]*vx+m[5]*vy+m[6]*vz+m[7]);
                pz+=wf*(m[8]*vx+m[9]*vy+m[10]*vz+m[11]);
                any=true;
            }
            if (!any) { px=c*vx+s*vy; py=-s*vx+c*vy; pz=scale*vz; }
            out[j].xyz[0]=px+pos0;
            out[j].xyz[1]=py+pos1;
            out[j].xyz[2]=pz+pos2;
            for (int k=0;k<3;++k) out[j].rgba[k]=nv->rgba[k]*(1.f/255.f);
            out[j].rgba[3]=1.f;
        }
        p+=vb;
        p=resident_align16(p);
        if (p>resident_state.gpu_size || ub>resident_state.gpu_size-p) goto fail;
        float *uv=(float *)(gpu+p);
        memcpy(uv,v->uvs+(size_t)b->vstart*2,ub);
        p+=ub;
        p=resident_align16(p);
        if (p>resident_state.gpu_size || ib>resident_state.gpu_size-p ||
            resident_gpu_draw_count>=RESIDENT_GPU_DRAWS) goto fail;
        u16 *indices=(u16 *)(gpu+p);
        memcpy(indices,v->indices+b->istart,ib);
        p+=ib;
        ResidentGpuDraw *d=&resident_gpu_draws[resident_gpu_draw_count++];
        d->verts=out; d->uvs=uv; d->indices=indices;
        d->count=b->icount; d->texture=b->texture; d->cutoff=b->cutoff;
    }
    resident_state.gpu_used=p;
    return true;

fail:
    resident_gpu_draw_count=first;
    return false;
}

static unsigned resident_collect(const OskAppFrame *f,ResidentCandidate *out) {
    unsigned n=0;
    const float *view=f->view.view;
    float far=f->interior?1400.f:900.f;
    float near=f->view.z_near>0.f?f->view.z_near:4.f;
    float ty=tanf(f->view.fov_y*.5f);
    if (!isfinite(ty) || ty<.01f) ty=.57735f;
    float tx=ty*C3D_AspectRatioTop;
    for (u32 slot=0;slot<RESIDENT_ACTOR_SLOTS;++slot) {
        OskActorInfo a;
        if (!osk_actors_debug_info(slot,&a) || a.dead) continue;
        int base=resident_model_for(&a);
        if (base<0 || (u32)base>=resident_state.model_count ||
            !isfinite(a.heading) || !isfinite(a.pos[0]) ||
            !isfinite(a.pos[1]) || !isfinite(a.pos[2])) continue;
        bool duplicate=false;
        for (unsigned j=0;j<n;++j) if (out[j].ref==a.ref_id) { duplicate=true; break; }
        if (duplicate) continue;
        float scale=resident_scale(&a);
        float c=cosf(a.heading)*scale,s=sinf(a.heading)*scale;
        const NpcModel *desc=resident_state.views[base].desc;
        float center[3]={
            c*desc->center[0]+s*desc->center[1]+a.pos[0],
            -s*desc->center[0]+c*desc->center[1]+a.pos[1],
            scale*desc->center[2]+a.pos[2]
        };
        float delta[3]={center[0]-f->view.cam_pos[0],center[1]-f->view.cam_pos[1],
                        center[2]-f->view.cam_pos[2]};
        float radius=desc->radius*scale+8.f;
        float depth=-(delta[0]*view[8]+delta[1]*view[9]+delta[2]*view[10]);
        float dist2=delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2];
        if (!isfinite(depth) || !isfinite(dist2) || !isfinite(radius) ||
            depth+radius<near || depth-radius>far || dist2>far*far) continue;
        float dx=fabsf(delta[0]*view[0]+delta[1]*view[1]+delta[2]*view[2])-depth*tx;
        float dy=fabsf(delta[0]*view[4]+delta[1]*view[5]+delta[2]*view[6])-depth*ty;
        float r2=radius*radius;
        if ((dx>0.f && dx*dx>r2*(1.f+tx*tx)) ||
            (dy>0.f && dy*dy>r2*(1.f+ty*ty))) continue;
        float px=a.pos[0]-f->view.cam_pos[0],py=a.pos[1]-f->view.cam_pos[1];
        u32 model=(u32)base+(px*px+py*py>185.f*185.f?RESIDENT_LOD_COUNT:0);
        if (model>=resident_state.model_count) continue;
        out[n++]=(ResidentCandidate){slot,a.ref_id,model,dist2};
    }
    for (unsigned i=1;i<n;++i) {
        ResidentCandidate key=out[i];
        unsigned j=i;
        while (j && out[j-1].dist2>key.dist2) { out[j]=out[j-1]; --j; }
        out[j]=key;
    }
    return n;
}

/* The caller has already bound the surface program and its projection, set
 * the three float attributes, depth testing and modulate.  Only geometry and
 * its texture/alpha state are changed here. */
static void residents_draw(const OskAppFrame *f,const ResidentCandidate *candidates,unsigned count) {
    if (!f || !resident_state.ok || !resident_state.gpu) return;
    resident_state.gpu_used=0;
    resident_gpu_draw_count=0;
    if (isfinite(f->dt) && f->dt>0.f && f->dt<1.f) resident_state.clock+=f->dt;
    if (isfinite(f->view.time_seconds)) resident_state.clock=f->view.time_seconds;
    unsigned actors=0;
    for (unsigned i=0;i<count && actors<RESIDENT_MAX_ACTORS;++i) {
        OskActorInfo a;
        if (!osk_actors_debug_info(candidates[i].slot,&a) || a.dead ||
            a.ref_id!=candidates[i].ref) continue;
        int base=resident_model_for(&a);
        if (base<0) continue;
        u32 model=candidates[i].model;
        if (model>=resident_state.model_count) continue;
        const ResidentView *v=&resident_state.views[model];
        size_t base_offset=resident_align16(resident_state.gpu_used);
        bool fits=base_offset<=resident_state.gpu_size &&
                  v->gpu_bytes<=resident_state.gpu_size-base_offset &&
                  v->desc->batch_count<=RESIDENT_GPU_DRAWS-resident_gpu_draw_count;
        if (!fits) {
            model=(u32)base+RESIDENT_LOD_COUNT;
            if (model>=resident_state.model_count) continue;
            v=&resident_state.views[model];
            fits=base_offset<=resident_state.gpu_size &&
                 v->gpu_bytes<=resident_state.gpu_size-base_offset &&
                 v->desc->batch_count<=RESIDENT_GPU_DRAWS-resident_gpu_draw_count;
            if (!fits) continue;
        }
        if (!resident_make_pose(&a,v) || !resident_skin(&a,v,base_offset)) continue;
        ++actors;
        ++resident_draws;
    }
    if (resident_state.gpu_used)
        GSPGPU_FlushDataCache(resident_state.gpu,resident_state.gpu_used);
    for (unsigned i=0;i<resident_gpu_draw_count;++i) {
        ResidentGpuDraw *d=&resident_gpu_draws[i];
        C3D_BufInfo *buf=C3D_GetBufInfo();
        BufInfo_Init(buf);
        if (BufInfo_Add(buf,d->verts,sizeof(RwVertex),2,0x10)<0 ||
            BufInfo_Add(buf,d->uvs,2*sizeof(float),1,2)<0) continue;
        if (omit107!=NO_TEXTURE107) C3D_TexBind(0,&resident_state.maps[d->texture]);
        C3D_AlphaTest(d->cutoff!=0,GPU_GEQUAL,d->cutoff);
        C3D_DrawElements(GPU_TRIANGLES,d->count,C3D_UNSIGNED_SHORT,d->indices);
    }
    C3D_AlphaTest(false,GPU_ALWAYS,0);
}

static void residents_shutdown(void) {
    if (resident_state.gpu || resident_state.map_count) C3D_FrameSync();
    resident_release();
}

#endif
