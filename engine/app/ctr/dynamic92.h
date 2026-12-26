/* Test 92/93: world-side skinned people, first-person arms, dynamic effect
 * meshes (world fire, light beams, spell art), material animation and NIF
 * particle billboards / trails on the PICA200 path.
 *
 * The engine (osk_app_frame) already builds the complete OskDrawList: world,
 * actors, player body, arrows, magic FX and particles.  This file consumes the
 * remaining kinds without changing the engine:
 *   - skinned models (OSK_VF_SKINNED + item->bones): CPU blend into a
 *     double-buffered linear arena, then the same surface shader;
 *   - effect static meshes of every pass (opaque coals, alpha-tested decals,
 *     translucent flames/smoke/beams) with the original BSEffectShader rules:
 *     BaseColor, vertex colour/alpha, view-angle falloff, palette colour and
 *     alpha, Effect_Lighting and external emittance;
 *   - OskMatAnimTable tracks (UV scroll, emissive colour/multiplier, alpha,
 *     falloff, alpha ref) evaluated on the frame clock;
 *   - OSK_SYNTH_PARTICLE billboards and OSK_SYNTH_RIBBON trails
 *     (world fire, embers, smoke, spell particles, effect shaders).
 *
 * PICA has one texture unit; dynfx92.h evaluates palette rows on the ARM11
 * from the original baked maps and preserves the released vertex programs'
 * inputs.  Indices from every source remain submesh-local (each stream is
 * bound at its own vertex base).  The union fields (bones / particles,
 * actor_tint / sun_verts, dither_fade / lod_cell_mask) are tested with the
 * same ownership rules as the producers. */
#include <osk/skin.h>
#include "skin95.h"
#include "../../world/synth_mesh.h"
#include "dynfx92.h"

enum {
    DYN_SKIN_CHOICES = 256,
    DYN_SKIN_PARTS = 128,
    DYN_SKIN_NV = 36000,
    DYN_SKIN_NI = 120000,
    DYN_FX_CHOICES = 96,
    DYN_FX_PARTS = 48,
    DYN_FX_NV = 6000,
    DYN_FX_NI = 12000,
    DYN_PTC_CHOICES = 64,
    DYN_PTC_SPRITES = 1000,
    DYN_PTC_NV = 4 * DYN_PTC_SPRITES
};

typedef struct {
    /* A pose changes XYZ every frame. Keep cached colours out of those
       cache lines, and UVs independent of lighting changes. */
    float skin_v[DYN_SKIN_NV][3];
    u8 skin_rgba[DYN_SKIN_NV][4];
    float skin_uv[DYN_SKIN_NV][2];
    u16 skin_idx[DYN_SKIN_NI];
    RwVertex fx_v[DYN_FX_NV];
    float fx_uv[DYN_FX_NV][2];
    u16 fx_idx[DYN_FX_NI];
    RwVertex ptc_v[DYN_PTC_NV];
    float ptc_uv[DYN_PTC_NV][2];
    u16 ptc_idx[6 * DYN_PTC_SPRITES];
} DynArena;

static DynArena *dyn_arena[2];
static unsigned dyn_bank, dyn_skin_nv, dyn_skin_ni, dyn_fx_nv, dyn_fx_ni;
static unsigned skin_slots[2];
/* Preserve the two original rounding rules: weights multiply by a
   reciprocal, vertex alpha and hair masks divide directly. */
static float skin_weight93[256],skin_unit93[256];
static unsigned dyn_ptc_v;
static bool dyn_ready, dyn_frame_active;
static unsigned dyn_skin_parts, dyn_fx_parts, dyn_sprites, dyn_missing, dyn_calls;
static unsigned skin_capacity96,skin_texture96,skin_culled96;
static unsigned dyn_body_parts, dyn_animated_fx, dyn_falloff_fx, dyn_palette_fx;
static unsigned dyn_skin_total, dyn_fx_total, dyn_ptc_total;

typedef struct {
    const OskDrawItem *d;
    float score;
    float x, y;
    unsigned tex, facetint;
    u16 cutoff;
    u8 blend_src, blend_dst, additive;
    u8 through, no_zwrite, no_ztest;
} DynChoice;

static DynChoice dyn_skin[DYN_SKIN_CHOICES], dyn_fx[DYN_FX_CHOICES], dyn_ptc[DYN_PTC_CHOICES];
static unsigned dyn_skin_count, dyn_fx_count, dyn_ptc_count;

static void dyn_ptc_indices(DynArena *a) {
    /* Each draw binds its own vertex base and reuses the same index prefix. */
    static const u8 corner[6] = {0, 1, 3, 3, 1, 2};
    for (unsigned j = 0; j < DYN_PTC_SPRITES; j++)
        for (unsigned k = 0; k < 6; k++)
            a->ptc_idx[6*j+k] = 4*j + corner[k];
    GSPGPU_FlushDataCache(a->ptc_idx, sizeof a->ptc_idx);
}

static bool dyn_init(void) {
    for (unsigned i=0;i<256;i++) {
        skin_weight93[i]=i*(1.f/255.f);
        skin_unit93[i]=i/255.f;
    }
    for (int i = 0; i < 2; i++) {
        dyn_arena[i] = linearMemAlign(sizeof(DynArena), 128);
        if (!dyn_arena[i]) {
            for (int j = 0; j < i; j++) linearFree(dyn_arena[j]);
            dyn_arena[0] = dyn_arena[1] = NULL;
            return false;
        }
        dyn_ptc_indices(dyn_arena[i]);
    }
    dyn_ready = true;
    return true;
}
static void dyn_shutdown(void) {
    skin_slots[0]=skin_slots[1]=0;
    for (int i = 0; i < 2; i++) if (dyn_arena[i]) { linearFree(dyn_arena[i]); dyn_arena[i] = NULL; }
    dyn_ready = false;
    dyn_frame_active = false;
}

/* Static submeshes the static model path must leave to dynamic92 (or drop,
 * like the reference renderer): effect meshes of every pass (world fire flame
 * cards, coals, smoke, light beams) and refraction-only surfaces. */
static bool dyn_owns_static(const OskDrawItem *d, const OskMaterial *mat) {
    if (!d || !mat) return false;
    if (mat->flags & OSK_MAT_REFRACTION) return true; /* dropped by reference */
    if (!(mat->flags & OSK_MAT_EFFECT) && mat->diffuse_key && mat->diffuse_key == mat->normal_key)
        return true; /* legacy refraction decoy, dropped by reference */
    if (!((mat->flags & OSK_MAT_EFFECT) || mat->shader_class == OSK_SHADER_EFFECT)) return false;
    if (mat->flags & (OSK_MAT_SKY | OSK_MAT_WATER)) return false;
    return true;
}

static void dyn_blend_for(const OskMaterial *m, DynChoice *c) {
    c->blend_src = m->blend_src;
    c->blend_dst = m->blend_dst;
    if (!(m->flags & OSK_MAT_ALPHA_BLEND)) { c->blend_src = 6; c->blend_dst = 7; }
    c->additive = ((m->flags & OSK_MAT_ALPHA_BLEND) && m->blend_dst == 0) ? 1 : 0;
}

static bool dyn_in_through(const OskAppFrame *f, unsigned i) {
    return f->draws.through_count && i >= f->draws.through_first &&
           i - f->draws.through_first < f->draws.through_count;
}

static bool dyn_sphere_visible(const OskFrameView *v, const float *w, const float sphere[4],
                               float tx, float ty, float *score, float *ox, float *oy) {
    float delta[3], scale2 = 1.f;
    for (int k = 0; k < 3; k++) {
        const float *r = w ? w + 4 * k : NULL;
        delta[k] = (r ? r[0] * sphere[0] + r[1] * sphere[1] + r[2] * sphere[2] + r[3] : sphere[k]) -
                   v->cam_pos[k];
        if (r && !k) scale2 = r[0] * r[0] + r[1] * r[1] + r[2] * r[2];
    }
    if (!(scale2 > 1e-8f)) scale2 = 1.f;
    float radius2 = sphere[3] * sphere[3] * scale2 + 4.f;
    const float *view = v->view;
    float depth = -(delta[0] * view[8] + delta[1] * view[9] + delta[2] * view[10]);
    if (depth + sqrtf(radius2) < v->z_near) return false;
    if (depth - sqrtf(radius2) > v->z_far) return false;
    if (depth < 0.f && depth * depth > radius2) return false;
    float dist2 = 1.f + delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2];
    float x = delta[0] * view[0] + delta[1] * view[1] + delta[2] * view[2];
    float y = delta[0] * view[4] + delta[1] * view[5] + delta[2] * view[6];
    float dx = fabsf(x) - depth * tx, dy = fabsf(y) - depth * ty;
    if ((dx > 0.f && dx * dx > radius2 * (1.f + tx * tx)) ||
        (dy > 0.f && dy * dy > radius2 * (1.f + ty * ty))) return false;
    *score = radius2 / dist2;
    *ox = x; *oy = y;
    return true;
}

/* Both actors and the player use OSK_DRAW_BODY. player_body.c emits the
 * player's geometry at zero sort depth, reversed for translucent draws. */
static bool dyn_player(const OskDrawItem *d) {
    return d->snow == OSK_DRAW_BODY &&
           (d->sort_key & 0xffffffu) == (d->pass == OSK_PASS_TRANSLUCENT ? 0xffffffu : 0u);
}

static void dyn_sort(DynChoice *a, unsigned n) {
    for (unsigned i = 1; i < n; i++) {
        DynChoice key = a[i];
        unsigned j = i;
        while (j && a[j - 1].score < key.score) { a[j] = a[j - 1]; --j; }
        a[j] = key;
    }
}

static unsigned dyn_map(u64 key) {
    if (!key) return 0;
    unsigned id=lookup_map(key);
    if (!id && dyn_missing<32)
        OSK_LOGI("CTR93 texture skip %08lx%08lx frame %u reads %u reason %s",
                 (unsigned long)(key>>32),(unsigned long)key,epoch,reads,
                 !ctr_sky_map(key)?"unindexed":reads>=map_read_limit?"read limit":"cache or IO");
    return id;
}

extern int ctr95_preview_active(void);
static bool preview_face95;
static void dyn_prepare(const OskAppFrame *f, float tx, float ty) {
    dyn_skin_count = dyn_fx_count = dyn_ptc_count = 0;
    if (!dyn_ready) return;
    dyn_pal_begin();
    const float *sun = f->view.sun_dir;
    (void)sun;
    preview_face95=false;
    for (unsigned i = 0; i < f->draws.count && dyn_skin_count < DYN_SKIN_CHOICES; i++) {
        const OskDrawItem *d = &f->draws.items[i];
        /* bones is unioned with particles/lod_cut: particle and LOD items are
         * not skinned and must stay out of this list. */
        if (!d->bones || !d->mesh || d->lod) continue;
        if (d->pass != OSK_PASS_OPAQUE && d->pass != OSK_PASS_ALPHA_TEST &&
            d->pass != OSK_PASS_TRANSLUCENT) continue;
        const u8 *base = (const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h = (const OskMeshHeader *)base;
        if (h->magic != OSK_MESH_MAGIC || h->vertex_format != OSK_VF_SKINNED ||
            d->submesh >= h->submesh_count) continue;
        if (!(h->flags & OSK_MESH_F_SKINNED) || !h->reserved[0]) continue;
        const OskSubmesh *s = (const OskSubmesh *)(base + h->submesh_offset) + d->submesh;
        if (s->material >= h->material_count || !s->index_count || !s->vertex_count) continue;
        const OskSkinHeader *sh = (const OskSkinHeader *)(base + h->reserved[0]);
        if (sh->magic != OSK_SKIN_MAGIC || d->submesh >= sh->submesh_count) continue;
        const OskSkinSubmesh *sp = (const OskSkinSubmesh *)(base + sh->palette_offset) + d->submesh;
        if (!sp->palette_count || sp->palette_count > OSK_SKIN_MAX_PALETTE) continue;
        const OskMaterial *mat = (const OskMaterial *)(base + h->material_offset) + s->material;
        float score, x, y;
        /* First-person hands can move outside the bind-pose bounds. */
        if (dyn_player(d)) {
            score = 1e9f;
            x = y = 0.f;
        } else if (d->snow==OSK_DRAW_BODY) {
            /* actor.c already tested the animated body. On a cart the root
             * is the vehicle, up to 380 units away from the seated actor.
             * Use the same posed depth for every piece of its outfit. */
            unsigned depth=d->sort_key&0xffffffu;
            if ((d->sort_key>>OSK_SORT_PASS_SHIFT)==OSK_PASS_TRANSLUCENT) depth=0xffffffu-depth;
            score=16777216.f-depth;
            x=y=0.f;
        } else if (!dyn_sphere_visible(&f->view, d->world, h->sphere, tx, ty, &score, &x, &y)) {
            skin_culled96++;
            continue;
        }
        unsigned tex = dyn_map(mat->diffuse_key);
        if (dyn_player(d) && osk_app_race_menu_open() && !tex) {
            static unsigned misses;
            if (misses++<12) OSK_LOGW("CTR95 preview texture %016llx shader %u vertices %u",
                (unsigned long long)mat->diffuse_key,mat->shader_class,(unsigned)s->vertex_count);
        }
        if (mat->diffuse_key && !tex) { dyn_missing++; skin_texture96++; continue; }
        if (mat->env_mask_key && (mat->flags & (OSK_MAT_PALETTE_COLOR | OSK_MAT_PALETTE_ALPHA)))
            dyn_pal_get(mat->env_mask_key); /* preload before C3D_FrameBegin */
        DynChoice *c = &dyn_skin[dyn_skin_count++];
        c->facetint = mat->shader_class==OSK_SHADER_FACEGEN ? dyn_map(mat->glow_key) : 0;
        c->d = d; c->score = score; c->x = x; c->y = y; c->tex = tex;
        c->cutoff = (u16)mat->alpha_ref;
        dyn_blend_for(mat, c);
        c->no_zwrite = (mat->flags & OSK_MAT_NO_ZWRITE) != 0;
        c->no_ztest = (mat->flags & OSK_MAT_NO_ZTEST) != 0;
        c->through = (dyn_in_through(f, i) || c->no_ztest) ? 1 : 0;
    }
    dyn_sort(dyn_skin, dyn_skin_count);

    for (unsigned i = 0; i < f->draws.count && dyn_fx_count < DYN_FX_CHOICES; i++) {
        const OskDrawItem *d = &f->draws.items[i];
        if (d->bones || !d->mesh || d->lod || d->particles) continue;
        if (d->pass != OSK_PASS_OPAQUE && d->pass != OSK_PASS_ALPHA_TEST &&
            d->pass != OSK_PASS_TRANSLUCENT) continue;
        const u8 *base = (const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h = (const OskMeshHeader *)base;
        if (h->magic != OSK_MESH_MAGIC || d->submesh >= h->submesh_count ||
            (h->vertex_format != OSK_VF_STATIC && h->vertex_format != OSK_VF_STATIC_NM)) continue;
        const OskSubmesh *s = (const OskSubmesh *)(base + h->submesh_offset) + d->submesh;
        if (s->material >= h->material_count || !s->index_count || !s->vertex_count) continue;
        const OskMaterial *mat = (const OskMaterial *)(base + h->material_offset) + s->material;
        const bool lit_anim = (mat->flags & OSK_MAT_SHADER_ANIM) &&
            (h->flags & OSK_MESH_F_MATANIM) && !(mat->flags & OSK_MAT_EFFECT) &&
            mat->shader_class != OSK_SHADER_EFFECT && s->vertex_count <= 512;
        if (!lit_anim && !dyn_owns_static(d, mat)) continue;
        /* Refraction decoys are claimed above so land_gpu drops them too, but
         * dynamic92 never draws them (no distortion pass on PICA200). */
        if (mat->flags & (OSK_MAT_REFRACTION | OSK_MAT_SKY | OSK_MAT_WATER)) continue;
        if (!lit_anim && !((mat->flags & OSK_MAT_EFFECT) || mat->shader_class == OSK_SHADER_EFFECT)) continue;
        if (!(mat->flags & OSK_MAT_EFFECT) && mat->diffuse_key && mat->diffuse_key == mat->normal_key) continue;
        float score, x, y;
        if (!dyn_sphere_visible(&f->view, d->world, s->sphere, tx, ty, &score, &x, &y)) continue;
        unsigned tex = dyn_map(mat->diffuse_key);
        if (mat->diffuse_key && !tex) { dyn_missing++; continue; }
        if (mat->env_mask_key && (mat->flags & (OSK_MAT_PALETTE_COLOR | OSK_MAT_PALETTE_ALPHA)))
            dyn_pal_get(mat->env_mask_key); /* preload before C3D_FrameBegin */
        DynChoice *c = &dyn_fx[dyn_fx_count++];
        c->d = d; c->score = score; c->x = x; c->y = y; c->tex = tex;
        c->cutoff = (u16)mat->alpha_ref;
        dyn_blend_for(mat, c);
        c->no_zwrite = (mat->flags & OSK_MAT_NO_ZWRITE) != 0;
        c->no_ztest = (mat->flags & OSK_MAT_NO_ZTEST) != 0;
        c->through = (dyn_in_through(f, i) || c->no_ztest) ? 1 : 0;
    }

    for (unsigned i = 0; i < f->draws.count; i++) {
        const OskDrawItem *d = &f->draws.items[i];
        if (!d->mesh || d->lod || d->pass != OSK_PASS_TRANSLUCENT) continue;
        if (!d->particles) continue; /* union: bones shares this storage */
        const u8 *base = (const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h = (const OskMeshHeader *)base;
        if (h->magic != OSK_MESH_MAGIC || !h->submesh_count || !h->material_count) continue;
        /* bones/particles share the union pointer; skinned meshes must not be
         * mistaken for synthetic effects. */
        if (h->vertex_format != OSK_VF_STATIC) continue;
        unsigned kind = osk_synth_kind(h); /* reserved[1] is matanim offset when flagged */
        if (kind != OSK_SYNTH_PARTICLE && kind != OSK_SYNTH_RIBBON) continue;
        if (kind == OSK_SYNTH_PARTICLE) {
            if (!d->particles->count || dyn_ptc_count >= DYN_PTC_CHOICES) continue;
        } else {
            if (!d->particles->verts || !d->particles->idx ||
                !d->particles->nverts || !d->particles->nidx) continue;
            if (dyn_fx_count >= DYN_FX_CHOICES) continue;
        }
        const OskSubmesh *s = (const OskSubmesh *)(base + h->submesh_offset);
        if (s->material >= h->material_count) continue;
        const OskMaterial *mat = (const OskMaterial *)(base + h->material_offset) + s->material;
        unsigned tex = kind == OSK_SYNTH_PARTICLE ? fx95_sprite(h, mat) : 0;
        if (!tex) tex = dyn_map(mat->diffuse_key);
        if (mat->diffuse_key && !tex) { dyn_missing++; continue; }
        if (mat->env_mask_key && (mat->flags & (OSK_MAT_PALETTE_COLOR | OSK_MAT_PALETTE_ALPHA)))
            dyn_pal_get(mat->env_mask_key); /* preload before C3D_FrameBegin */
        const float *sph = d->particles->sphere;
        float dx = sph[0] - f->view.cam_pos[0], dy = sph[1] - f->view.cam_pos[1],
              dz = sph[2] - f->view.cam_pos[2];
        float score = sph[3] > 0.f ? sph[3] * sph[3] / (dx * dx + dy * dy + dz * dz + 1.f) : 0.f;
        DynChoice *c;
        if (kind == OSK_SYNTH_RIBBON) {
            c = &dyn_fx[dyn_fx_count++];
            c->cutoff = (u16)mat->alpha_ref;
        } else {
            c = &dyn_ptc[dyn_ptc_count++];
            c->cutoff = 0;
        }
        c->d = d; c->score = score; c->x = c->y = 0.f; c->tex = tex;
        dyn_blend_for(mat, c);
        c->no_zwrite = (mat->flags & OSK_MAT_NO_ZWRITE) != 0;
        c->no_ztest = (mat->flags & OSK_MAT_NO_ZTEST) != 0;
        c->through = (dyn_in_through(f, i) || c->no_ztest) ? 1 : 0;
    }
    dyn_sort(dyn_fx, dyn_fx_count);
    dyn_sort(dyn_ptc, dyn_ptc_count);
}

/* ------------------------------------------------------------------ draw */
static GPU_BLENDFACTOR dyn_ni_factor(u8 f) {
    /* NiAlphaProperty::AlphaFunction: 0 ONE .. 10 SRC_ALPHA_SATURATE */
    switch (f) {
    case 0: return GPU_ONE;
    case 1: return GPU_ZERO;
    case 2: return GPU_SRC_COLOR;
    case 3: return GPU_ONE_MINUS_SRC_COLOR;
    case 4: return GPU_DST_COLOR;
    case 5: return GPU_ONE_MINUS_DST_COLOR;
    case 6: return GPU_SRC_ALPHA;
    case 7: return GPU_ONE_MINUS_SRC_ALPHA;
    case 8: return GPU_DST_ALPHA;
    case 9: return GPU_ONE_MINUS_DST_ALPHA;
    default: return GPU_SRC_ALPHA; /* saturate is not a PICA factor */
    }
}

static void dyn_set_state(bool blended, bool depth_test, bool depth_write,
                          bool alpha_test, bool alpha_gt, unsigned cutoff,
                          const DynChoice *c) {
    if (depth_test)
        C3D_DepthTest(true, GPU_GREATER, depth_write ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
    else
        C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    if (blended) {
        C3D_AlphaTest(false, GPU_ALWAYS, 0);
        GPU_BLENDFACTOR src = dyn_ni_factor(c->blend_src);
        GPU_BLENDFACTOR dst = dyn_ni_factor(c->blend_dst);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, src, dst, GPU_ONE, GPU_ZERO);
    } else {
        C3D_AlphaTest(alpha_test, alpha_gt ? GPU_GREATER : GPU_GEQUAL, cutoff);
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    }
}

/* Skin one item into the arena.  Returns true when a draw was emitted. */
/* Read an actor mask in the original DDS UV convention, before PICA's V flip.
   The diffuse texture itself is still filtered per pixel on the GPU. */
static void dyn_actor_sample(unsigned id,float u,float v,float rgb[3]) {
    const typeof(*maps) *m=maps+id;
    static const u8 spread[8]={0,1,4,5,16,17,20,21};
    unsigned w=m->tex.width,h=m->tex.height;
    unsigned x=(int)(u*w)&(w-1), y=(int)(v*h)&(h-1);
    unsigned off=((y>>3)*(w>>3)+(x>>3))*64+spread[x&7]+2*spread[y&7];
    u16 p=((const u16 *)m->tex.data)[off];
    if (m->rgb) {
        rgb[0]=(p>>11)/31.f; rgb[1]=((p>>5)&63)/63.f; rgb[2]=(p&31)/31.f;
    } else {
        rgb[0]=(p>>12)/15.f; rgb[1]=((p>>8)&15)/15.f; rgb[2]=((p>>4)&15)/15.f;
    }
}
static unsigned dyn_face_draws,dyn_skin_tints,dyn_hair_draws;
/* Reuse the attributes already in this bank only if the previous draw
   occupied the same range. A shorter frame invalidates its unused tail. */
typedef struct {
    u32 mesh,sub,vo,io,tex,mask,lod_offset;
    u8 tint[4],actor[4],shade;
    float sun[3];
} SkinStamp93;
static SkinStamp93 skin_stamps[2][DYN_SKIN_CHOICES];
static unsigned skin_slot,skin_cached,skin_vertices,skin_rigid;
static unsigned skin_dirty_v,skin_dirty_i,skin_dirty_rgba;
static unsigned skin_first_v,skin_first_i,skin_first_rgba;
static void skin_forget93(u32 mesh) {
    for (unsigned b=0;b<2;b++) for (unsigned i=0;i<skin_slots[b];i++)
        if (skin_stamps[b][i].mesh==mesh) skin_stamps[b][i].mesh=0;
}

/* Quantization is identical for the entire mesh. Fold it into each bone
   matrix once, rather than decode the position for every vertex. */
static unsigned skin_positions93(float dst[][3],const u8 *src,unsigned count,
                                const OskMeshHeader *h,float m[][12],unsigned pal,
                                const Skin95Ref *refs) {
    for (unsigned i=0;i<pal;i++) for (int r=0;r<3;r++) {
        float *p=m[i]+4*r;
        for (int k=0;k<3;k++) {
            p[3]+=p[k]*h->pos_bias[k];
            p[k]*=h->pos_scale[k];
        }
    }
    unsigned rigid=0;
    if (refs) {
        for (unsigned j=0;j<count;j++) {
            const Skin95Ref *v=refs+j;
            const s16 *q=(const s16 *)(src+32u*v->source);
            float x=q[0],y=q[1],z=q[2];
            const float *p=m[v->bone[0]];
            float a=p[0]*x+p[1]*y+p[2]*z+p[3];
            float b=p[4]*x+p[5]*y+p[6]*z+p[7];
            float c=p[8]*x+p[9]*y+p[10]*z+p[11];
            if (v->weight[1]) {
                p=m[v->bone[1]];
                float t=skin_weight93[v->weight[1]];
                a+=t*(p[0]*x+p[1]*y+p[2]*z+p[3]-a);
                b+=t*(p[4]*x+p[5]*y+p[6]*z+p[7]-b);
                c+=t*(p[8]*x+p[9]*y+p[10]*z+p[11]-c);
            } else rigid++;
            dst[j][0]=a; dst[j][1]=b; dst[j][2]=c;
        }
        return rigid;
    }
    for (unsigned j=0;j<count;j++,src+=h->vertex_stride) {
        const s16 *q=(const s16 *)src;
        float x=q[0],y=q[1],z=q[2];
        float *out=dst[j];
        if (src[28]==255 && src[24]<pal) {
            const float *p=m[src[24]];
            out[0]=p[0]*x+p[1]*y+p[2]*z+p[3];
            out[1]=p[4]*x+p[5]*y+p[6]*z+p[7];
            out[2]=p[8]*x+p[9]*y+p[10]*z+p[11];
            rigid++;
            continue;
        }
        float a=0,b=0,c=0;
        for (unsigned k=0;k<4;k++) {
            if (!src[28+k] || src[24+k]>=pal) continue;
            const float *p=m[src[24+k]];
            float w=skin_weight93[src[28+k]];
            a+=w*(p[0]*x+p[1]*y+p[2]*z+p[3]);
            b+=w*(p[4]*x+p[5]*y+p[6]*z+p[7]);
            c+=w*(p[8]*x+p[9]*y+p[10]*z+p[11]);
        }
        out[0]=a; out[1]=b; out[2]=c;
    }
    return rigid;
}
/* actor.c emits the same sort depth for the head, clothing and body even
 * when they have separate transforms. Reserve both passes before drawing. */
static const Skin95Range *skin_plan96[DYN_SKIN_CHOICES];
static unsigned skin_groups96,skin_omitted96,skin_min_v96,skin_min_i96;
static bool trace_seat96;
static const Skin95Range *skin_cost96(const OskAppFrame *f,const DynChoice *c,unsigned minimum,
                                      unsigned *v,unsigned *n) {
    const OskDrawItem *d=c->d;
    const u8 *base=(const void *)(uintptr_t)d->mesh;
    const OskMeshHeader *h=(const void *)base;
    const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
    const OskSkinHeader *sh=(const void *)(base+h->reserved[0]);
    const OskSkinSubmesh *sp=(const OskSkinSubmesh *)(base+sh->palette_offset)+d->submesh;
    unsigned item=(unsigned)(d-f->draws.items);
    float distance=d->snow==OSK_DRAW_BODY && !dyn_player(d)?
        f->view.z_near+(16777216.f-c->score)*(f->view.z_far-f->view.z_near)/16777215.f:-1.f;
    const Skin95Range *lod=skin95_choose(h,d->submesh,sp->palette_count,d->world,f->view.cam_pos,
        item>=f->fp_first && item-f->fp_first<f->fp_count,distance,minimum);
    *v+=lod?lod->vertices:s->vertex_count;
    *n+=lod?lod->indices:s->index_count;
    return lod;
}
static void skin_plan_frame96(const OskAppFrame *f) {
    unsigned nv=0,ni=0,count=0;
    skin_groups96=skin_omitted96=0;
    /* Reserve the cheapest representation for each remaining body. Spend
     * only the surplus on closer actors, including translucent head parts. */
    static struct { unsigned v,n; } reserve96[DYN_SKIN_CHOICES+1];
    unsigned rv=0,rn=0;
    reserve96[dyn_skin_count].v=reserve96[dyn_skin_count].n=0;
    for (unsigned j=dyn_skin_count;j--;) {
        skin_cost96(f,dyn_skin+j,2,&rv,&rn);
        reserve96[j].v=rv; reserve96[j].n=rn;
    }
    skin_min_v96=rv; skin_min_i96=rn;
    for (unsigned first=0;first<dyn_skin_count;) {
        const DynChoice *c=dyn_skin+first;
        bool body=c->d->snow==OSK_DRAW_BODY;
        unsigned end=first+1;
        while (body && end<dyn_skin_count && dyn_skin[end].score==c->score) end++;
        unsigned v=0,n=0;
        bool fits=false;
        for (unsigned quality=0;quality<=2;quality++) {
            v=n=0;
            for (unsigned j=first;j<end;j++)
                skin_plan96[count+j-first]=skin_cost96(f,dyn_skin+j,quality,&v,&n);
            if (quality<2 && !dyn_player(c->d) &&
                (nv+v+reserve96[end].v>DYN_SKIN_NV || ni+n+reserve96[end].n>DYN_SKIN_NI)) continue;
            if (nv+v<=DYN_SKIN_NV && ni+n<=DYN_SKIN_NI && count+end-first<=DYN_SKIN_PARTS) {
                fits=true;
                break;
            }
        }
        if (trace_seat96)
            OSK_LOGI("CTR96 group depth %.0f parts %u vertices %u indices %u fit %u",
                     16777216.f-c->score,end-first,v,n,(unsigned)fits);
        if (fits) {
            nv+=v; ni+=n;
            if (count!=first) memmove(dyn_skin+count,dyn_skin+first,(end-first)*sizeof *dyn_skin);
            count+=end-first;
            skin_groups96++;
        } else skin_omitted96++;
        first=end;
    }
    dyn_skin_count=count;
}
static bool dyn_skin_item(DynArena *a, const DynChoice *c, const OskAppFrame *f) {
    const OskDrawItem *d = c->d;
    const u8 *base = (const void *)(uintptr_t)d->mesh;
    const OskMeshHeader *h = (const OskMeshHeader *)base;
    const OskSubmesh *s = (const OskSubmesh *)(base + h->submesh_offset) + d->submesh;
    const OskMaterial *mat = (const OskMaterial *)(base + h->material_offset) + s->material;
    const OskSkinHeader *sh = (const OskSkinHeader *)(base + h->reserved[0]);
    const OskSkinSubmesh *sp = (const OskSkinSubmesh *)(base + sh->palette_offset) + d->submesh;
    unsigned pal = sp->palette_count;
    if (pal > OSK_SKIN_MAX_PALETTE) return false;
    const Skin95Range *lod=skin_plan96[c-dyn_skin];
    const Skin95Ref *refs=NULL;
    OskSubmesh reduced;
    if (lod) {
        reduced=*s;
        reduced.vertex_count=lod->vertices;
        reduced.index_count=lod->indices;
        s=&reduced;
        pal=lod->palette;
        refs=skin95_refs(base,lod);
    }
    if (dyn_skin_nv + s->vertex_count > DYN_SKIN_NV ||
        dyn_skin_ni + s->index_count > DYN_SKIN_NI) { skin_capacity96++; return false; }
    static const float identity[12] = {1,0,0,0, 0,1,0,0, 0,0,1,0};
    const float *w = d->world ? d->world : identity;
    const float *bones = d->bones;
    float comb[OSK_SKIN_MAX_PALETTE][12];
    for (unsigned j = 0; j < pal; j++) {
        const float *b = bones + 12 * (lod ? base[lod->offset+j] : j);
        for (int r = 0; r < 3; r++) for (int k = 0; k < 4; k++) {
            float v = w[r * 4] * b[k] + w[r * 4 + 1] * b[4 + k] +
                      w[r * 4 + 2] * b[8 + k] + (k == 3 ? w[r * 4 + 3] : 0.f);
            comb[j][r * 4 + k] = v;
        }
    }
    DynFxMat q;
    dyn_fxmat_init(&q, h, s->material, mat, &f->view);
    bool effect = q.effect != 0;
    bool falloff_on = effect && (mat->flags & OSK_MAT_EFFECT_FALLOFF) != 0;
    float sx = q.s.uv_scale[0] != 0.f ? q.s.uv_scale[0] : 1.f;
    float sy = q.s.uv_scale[1] != 0.f ? q.s.uv_scale[1] : 1.f;
    float sun[3];
    const float *sd = f->view.sun_dir;
    for (int k = 0; k < 3; k++) sun[k] = w[k] * sd[0] + w[k + 4] * sd[1] + w[k + 8] * sd[2];
    const u8 *src = base + h->vertex_offset + s->vertex_first * h->vertex_stride;
    const float *scl = h->pos_scale, *bias = h->pos_bias;
    float (*outv)[3] = a->skin_v + dyn_skin_nv;
    u8 (*rgba)[4] = a->skin_rgba + dyn_skin_nv;
    float (*outuv)[2] = a->skin_uv + dyn_skin_nv;
    bool blended = d->pass == OSK_PASS_TRANSLUCENT || c->through;
    float shade_keep = 1.f - (float)d->sun_shade * (1.f / 255.f);
    bool hair=!effect && mat->shader_class==OSK_SHADER_HAIR;
    bool skin=!effect && mat->shader_class==OSK_SHADER_SKIN && d->actor_tint[3];
    bool face=!effect && c->facetint;
    bool colorize=hair || skin || face;
    bool portrait=dyn_player(d) && ctr95_preview_active();
    SkinStamp93 *stamp=&skin_stamps[dyn_bank][skin_slot];
    bool stable=!portrait && !effect && !q.touched && !(mat->flags&OSK_MAT_SHADER_ANIM);
    bool same=stable && skin_slot<skin_slots[dyn_bank] && stamp->mesh==d->mesh &&
        stamp->sub==d->submesh && stamp->lod_offset==(lod ? lod->offset : 0);
    bool uv_hit=same && stamp->vo==dyn_skin_nv;
    bool idx_hit=same && stamp->io==dyn_skin_ni;
    bool hit=uv_hit && idx_hit && stamp->tex==c->tex && stamp->mask==c->facetint && stamp->shade==d->sun_shade &&
        !memcmp(stamp->tint,d->tint,4) && !memcmp(stamp->actor,d->actor_tint,4);
    for (int k=0;hit && k<3;k++) hit=fabsf(stamp->sun[k]-sun[k])<.003f;
    skin_slot++;
    skin_vertices+=s->vertex_count;
    if (!idx_hit) {
        if (!skin_dirty_i) skin_first_i=dyn_skin_ni;
        skin_dirty_i=dyn_skin_ni+s->index_count;
    }
    if (hit) {
        skin_cached+=s->vertex_count;
        skin_rigid+=skin_positions93(outv,src,s->vertex_count,h,comb,pal,refs);
    } else {
    if (!skin_dirty_rgba) skin_first_rgba=dyn_skin_nv;
    skin_dirty_rgba=dyn_skin_nv+s->vertex_count;
    if (!uv_hit) {
        if (!skin_dirty_v) skin_first_v=dyn_skin_nv;
        skin_dirty_v=dyn_skin_nv+s->vertex_count;
    }
    *stamp=(SkinStamp93){.mesh=stable?d->mesh:0,.sub=d->submesh,.vo=dyn_skin_nv,.io=dyn_skin_ni,
                         .tex=c->tex,.mask=c->facetint,.shade=d->sun_shade,.lod_offset=lod?lod->offset:0};
    memcpy(stamp->tint,d->tint,4);
    memcpy(stamp->actor,d->actor_tint,4);
    memcpy(stamp->sun,sun,sizeof sun);
    float tint[3];
    if (colorize) {
        osk_material_tint(mat,tint);
        if (d->actor_tint[3]) for (int k=0;k<3;k++)
            tint[k]=d->actor_tint[k]*(d->actor_tint[3]/255.f);
    }
    const u8 *src0=src;
    for (u32 j = 0; j < s->vertex_count; j++) {
        src=src0+(refs ? refs[j].source : j)*h->vertex_stride;
        const s16 *q0 = (const s16 *)src;
        float px = q0[0] * scl[0] + bias[0];
        float py = q0[1] * scl[1] + bias[1];
        float pz = q0[2] * scl[2] + bias[2];
        const u8 *bi = refs ? refs[j].bone : src + 24;
        const u8 *bw = refs ? refs[j].weight : src + 28;
        const s8 *nrm = (const s8 *)(src + 8);
        float ox = 0.f, oy = 0.f, oz = 0.f;
        float wn[3] = {0.f, 0.f, 0.f};
        if (!falloff_on && bw[0]==255 && bi[0]<pal) {
            /* A relight still needs the original, unfolded cold-path
               arithmetic, but a single weight of 255 multiplies by one. */
            const float *m=comb[bi[0]];
            ox=m[0]*px+m[1]*py+m[2]*pz+m[3];
            oy=m[4]*px+m[5]*py+m[6]*pz+m[7];
            oz=m[8]*px+m[9]*py+m[10]*pz+m[11];
            skin_rigid++;
        } else for (int k = 0; k < (refs ? 2 : 4); k++) {
            unsigned wt = bw[k], bone = bi[k];
            if (!wt || bone >= pal) continue;
            const float *m = comb[bone];
            /* skin.h guarantees weights summing to 255. */
            float wf = skin_weight93[wt];
            ox += wf * (m[0] * px + m[1] * py + m[2] * pz + m[3]);
            oy += wf * (m[4] * px + m[5] * py + m[6] * pz + m[7]);
            oz += wf * (m[8] * px + m[9] * py + m[10] * pz + m[11]);
            if (falloff_on) {
                float nf[3] = {(float)nrm[0], (float)nrm[1], (float)nrm[2]};
                wn[0] += wf * (m[0] * nf[0] + m[1] * nf[1] + m[2] * nf[2]);
                wn[1] += wf * (m[4] * nf[0] + m[5] * nf[1] + m[6] * nf[2]);
                wn[2] += wf * (m[8] * nf[0] + m[9] * nf[1] + m[10] * nf[2]);
            }
        }
        outv[j][0] = ox; outv[j][1] = oy; outv[j][2] = oz;
        float u=0.f,v0=0.f;
        if (!uv_hit || skin || face) {
            u=model_uv(((const u16 *)src)[6])*sx+q.s.uv_offset[0];
            v0=model_uv(((const u16 *)src)[7])*sy+q.s.uv_offset[1];
            if (!uv_hit) {
                outuv[j][0]=u;
                outuv[j][1]=1.f-v0;
            }
        }
        if (effect) {
            float fade = falloff_on ? dyn_fx_falloff(&q, wn, outv[j], f->view.cam_pos) : 1.f;
            float color[4];
            dyn_fx_shade(&q, outv[j], src + 16, d->tint, fade, color);
            for (int k=0;k<4;k++) rgba[j][k]=(u8)(255.f*fminf(1.f,fmaxf(0.f,color[k]))+.5f);
        } else {
            float light = 1.f;
            const s8 *n = nrm;
            float dot = (n[0] * sun[0] + n[1] * sun[1] + n[2] * sun[2]) / 127.f;
            /* ARM11 newlib calls out for each fminf/fmaxf. */
            dot = dot > 0.f ? (dot < 1.f ? dot : 1.f) : 0.f;
            float full = sqrtf(0.38f + 0.52f * dot);
            float k = sqrtf(0.38f);
            light = (k + (full - k) * shade_keep) / 255.f;
            if (portrait) light=(1.03f+.22f*dot)/255.f;
            float rgb[3];
            for (int k2 = 0; k2 < 3; k2++) rgb[k2] = src[16 + k2] * light;
            if (d->tint[3]) for (int k2 = 0; k2 < 3; k2++) rgb[k2] *= d->tint[k2] * (1.f / 255.f);
            if (hair) {
                float mask=skin_unit93[src[17]];
                for (int k2=0;k2<3;k2++)
                    rgb[k2]=127.5f*light*(1.f+mask*(tint[k2]-1.f));
            } else if (face || skin) {
                float diffuse[3]={.5f,.5f,.5f};
                if (face) dyn_actor_sample(c->facetint,u,v0,tint);
                if (c->tex) dyn_actor_sample(c->tex,u,v0,diffuse);
                /* mesh.h: c*c + 2*T*c*(1-c); TEV supplies 2*c. */
                for (int k2=0;k2<3;k2++)
                    rgb[k2]*=.5f*diffuse[k2]+tint[k2]*(1.f-diffuse[k2]);
            }
            for (int k2 = 0; k2 < 3; k2++) rgba[j][k2]=(u8)(rgb[k2]<1.f?rgb[k2]*255.f+.5f:255.f);
            float a = (mat->flags & OSK_MAT_VERTEX_ALPHA) ? skin_unit93[src[19]] : 1.f;
            if (q.s.alpha > 0.f || (q.touched & (1u << OSK_MATANIM_ALPHA))) a *= q.s.alpha;
            rgba[j][3]=(u8)(a<1.f?a*255.f+.5f:255.f);
        }
    }
    }
    u16 *outi = a->skin_idx + dyn_skin_ni;
    const u16 *idx = refs ? (const u16 *)(refs+s->vertex_count) :
        (const u16 *)(base + h->index_offset) + s->index_first;
    /* All streams are bound at the submesh start; OSKM indices are local. */
    if (!idx_hit) memcpy(outi, idx, s->index_count * sizeof(*idx));
    dyn_skin_nv += s->vertex_count;
    dyn_skin_ni += s->index_count;
    bool depth_test = !(c->through || c->no_ztest);
    bool depth_write = !blended && !c->no_zwrite;
    bool alpha_test = !blended && (effect || (mat->flags & OSK_MAT_ALPHA_TEST) != 0);
    unsigned cutoff = (effect && !(mat->flags & OSK_MAT_ALPHA_TEST)) ? 0u : q.cutoff;
    dyn_set_state(blended, depth_test, depth_write, alpha_test, effect, cutoff, c);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    if (BufInfo_Add(buf, outv, sizeof(*outv), 1, 0) < 0) return false;
    if (BufInfo_Add(buf, rgba, sizeof(*rgba), 1, 1) < 0) return false;
    if (BufInfo_Add(buf, outuv, sizeof(*outuv), 1, 2) < 0) return false;
    C3D_TexBind(0, &maps[c->tex].tex);
    if (colorize) C3D_TexEnvScale(C3D_GetTexEnv(0),C3D_RGB,GPU_TEVSCALE_2);
    C3D_DrawElements(GPU_TRIANGLES, s->index_count, C3D_UNSIGNED_SHORT, outi);
    if (portrait && mat->shader_class==OSK_SHADER_SKIN && s->vertex_count>400 && c->tex &&
        fabsf(outv[0][2]-f->view.cam_pos[2])<24.f) preview_face95=true;
    if (colorize) C3D_TexEnvScale(C3D_GetTexEnv(0),C3D_RGB,GPU_TEVSCALE_1);
    dyn_face_draws+=face; dyn_skin_tints+=skin; dyn_hair_draws+=hair;
    dyn_calls++;
    dyn_skin_parts++;
    dyn_body_parts += dyn_player(d);
    return true;
}

/* Particle trails: OskParticleDraw.verts/idx (OSK_SYNTH_RIBBON), already in
 * two crossed bands per segment with local indices. */
static bool dyn_ribbon_item(DynArena *a, const DynChoice *c, const OskAppFrame *f) {
    const OskDrawItem *d = c->d;
    const u8 *base = (const void *)(uintptr_t)d->mesh;
    const OskMeshHeader *h = (const OskMeshHeader *)base;
    const OskParticleDraw *pd = d->particles;
    if (!pd || !pd->verts || !pd->idx || !pd->nverts || !pd->nidx) return false;
    const OskSubmesh *s = (const OskSubmesh *)(base + h->submesh_offset);
    if (s->material >= h->material_count) return false;
    const OskMaterial *mat = (const OskMaterial *)(base + h->material_offset) + s->material;
    if (dyn_fx_nv + pd->nverts > DYN_FX_NV || dyn_fx_ni + pd->nidx > DYN_FX_NI) return false;
    static const float identity[12] = {1,0,0,0, 0,1,0,0, 0,0,1,0};
    const float *w = d->world ? d->world : identity;
    DynFxMat q;
    dyn_fxmat_init(&q, h, 0, mat, &f->view);
    float sx = q.s.uv_scale[0] != 0.f ? q.s.uv_scale[0] : 1.f;
    float sy = q.s.uv_scale[1] != 0.f ? q.s.uv_scale[1] : 1.f;
    bool falloff_on = q.effect && (mat->flags & OSK_MAT_EFFECT_FALLOFF) != 0;
    const OskSynthVert *sv = (const OskSynthVert *)pd->verts;
    RwVertex *outv = a->fx_v + dyn_fx_nv;
    float (*outuv)[2] = a->fx_uv + dyn_fx_nv;
    for (u32 j = 0; j < pd->nverts; j++, sv++) {
        float p[3] = {sv->pos[0] * h->pos_scale[0] + h->pos_bias[0],
                      sv->pos[1] * h->pos_scale[1] + h->pos_bias[1],
                      sv->pos[2] * h->pos_scale[2] + h->pos_bias[2]};
        RwVertex *v = outv + j;
        for (int k = 0; k < 3; k++) {
            const float *r = w + 4 * k;
            v->xyz[k] = r[0] * p[0] + r[1] * p[1] + r[2] * p[2] + r[3];
        }
        float fade = 1.f;
        if (falloff_on) {
            float nw[3];
            for (int k = 0; k < 3; k++)
                nw[k] = w[4 * k] * sv->nrm[0] + w[4 * k + 1] * sv->nrm[1] + w[4 * k + 2] * sv->nrm[2];
            fade = dyn_fx_falloff(&q, nw, v->xyz, f->view.cam_pos);
        }
        float out[4];
        dyn_fx_shade(&q, v->xyz, sv->col, d->tint, fade, out);
        for (int k = 0; k < 4; k++) v->rgba[k] = out[k];
        for (int k = 0; k < 2; k++) {
            float t = model_uv(sv->uv[k]) * (k ? sy : sx) + q.s.uv_offset[k];
            outuv[j][k] = t;
        }
        outuv[j][1] = 1.f - outuv[j][1];
    }
    u16 *outi = a->fx_idx + dyn_fx_ni;
    memcpy(outi, pd->idx, pd->nidx * sizeof(u16));
    dyn_fx_nv += pd->nverts;
    dyn_fx_ni += pd->nidx;
    bool depth_test = !(c->through || c->no_ztest);
    dyn_set_state(true, depth_test, false, false, false, q.cutoff, c);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    if (BufInfo_Add(buf, outv, sizeof(RwVertex), 2, 0x10) < 0) return false;
    if (BufInfo_Add(buf, outuv, 2 * sizeof(float), 1, 2) < 0) return false;
    C3D_TexBind(0, &maps[c->tex].tex);
    C3D_DrawElements(GPU_TRIANGLES, pd->nidx, C3D_UNSIGNED_SHORT, outi);
    dyn_calls++;
    dyn_fx_parts++;
    return true;
}

static bool dyn_fx_item(DynArena *a, const DynChoice *c, const OskAppFrame *f) {
    const OskDrawItem *d = c->d;
    const u8 *base = (const void *)(uintptr_t)d->mesh;
    const OskMeshHeader *h = (const OskMeshHeader *)base;
    if (osk_synth_kind(h) == OSK_SYNTH_RIBBON && d->particles)
        return dyn_ribbon_item(a, c, f);
    const OskSubmesh *s = (const OskSubmesh *)(base + h->submesh_offset) + d->submesh;
    const OskMaterial *mat = (const OskMaterial *)(base + h->material_offset) + s->material;
    if (dyn_fx_nv + s->vertex_count > DYN_FX_NV || dyn_fx_ni + s->index_count > DYN_FX_NI) return false;
    static const float identity[12] = {1,0,0,0, 0,1,0,0, 0,0,1,0};
    const float *w = d->world ? d->world : identity;
    bool blended = d->pass == OSK_PASS_TRANSLUCENT || c->through;
    DynFxMat q;
    dyn_fxmat_init(&q, h, s->material, mat, &f->view);
    float sx = q.s.uv_scale[0] != 0.f ? q.s.uv_scale[0] : 1.f;
    float sy = q.s.uv_scale[1] != 0.f ? q.s.uv_scale[1] : 1.f;
    bool falloff_on = q.effect && (mat->flags & OSK_MAT_EFFECT_FALLOFF) != 0;
    const u8 *src = base + h->vertex_offset + s->vertex_first * h->vertex_stride;
    RwVertex *outv = a->fx_v + dyn_fx_nv;
    float sun[3];
    if (!q.effect) for (int k=0;k<3;k++)
        sun[k]=(w[k]*f->view.sun_dir[0]+w[k+4]*f->view.sun_dir[1]+w[k+8]*f->view.sun_dir[2])/127.f;
    float (*outuv)[2] = a->fx_uv + dyn_fx_nv;
    for (u32 j = 0; j < s->vertex_count; j++, src += h->vertex_stride) {
        const s16 *q0 = (const s16 *)src;
        float p[3] = {q0[0] * h->pos_scale[0] + h->pos_bias[0],
                      q0[1] * h->pos_scale[1] + h->pos_bias[1],
                      q0[2] * h->pos_scale[2] + h->pos_bias[2]};
        RwVertex *v = outv + j;
        for (int k = 0; k < 3; k++) {
            const float *r = w + 4 * k;
            v->xyz[k] = r[0] * p[0] + r[1] * p[1] + r[2] * p[2] + r[3];
        }
        float fade = 1.f;
        if (falloff_on) {
            const s8 *n = (const s8 *)(src + 8);
            float nw[3];
            for (int k = 0; k < 3; k++)
                nw[k] = w[4 * k] * n[0] + w[4 * k + 1] * n[1] + w[4 * k + 2] * n[2];
            fade = dyn_fx_falloff(&q, nw, v->xyz, f->view.cam_pos);
        }
        float out[4];
        if (q.effect) dyn_fx_shade(&q, v->xyz, src + 16, d->tint, fade, out);
        else {
            /* Lit candle and brazier shapes use lighting-shader controllers,
               not the effect shader's palette semantics. */
            const s8 *n=(const s8 *)(src+8);
            float dot=n[0]*sun[0]+n[1]*sun[1]+n[2]*sun[2];
            float light=sqrtf(.38f+.52f*fminf(1.f,fmaxf(0.f,dot)));
            for (int k=0;k<3;k++)
                out[k]=fminf(1.f,src[16+k]*(light+q.er[k])/255.f);
            out[3]=q.s.alpha*((mat->flags&OSK_MAT_VERTEX_ALPHA)?src[19]/255.f:1.f);
        }
        for (int k = 0; k < 4; k++) v->rgba[k] = out[k];
        for (int k = 0; k < 2; k++) {
            float t = model_uv(((const u16 *)src)[6 + k]) * (k ? sy : sx) + q.s.uv_offset[k];
            outuv[j][k] = t;
        }
        outuv[j][1] = 1.f - outuv[j][1];
    }
    u16 *outi = a->fx_idx + dyn_fx_ni;
    const u16 *idx = (const u16 *)(base + h->index_offset) + s->index_first;
    /* Local indices relative to s->vertex_first; outv is the submesh base. */
    memcpy(outi, idx, s->index_count * sizeof(*idx));
    dyn_fx_nv += s->vertex_count;
    dyn_fx_ni += s->index_count;
    bool depth_test = !(c->through || c->no_ztest);
    bool depth_write = !blended && !c->no_zwrite;
    bool alpha_test = !blended && (q.effect || (mat->flags & OSK_MAT_ALPHA_TEST));
    unsigned cutoff = (mat->flags & OSK_MAT_ALPHA_TEST) ? q.cutoff : 0u;
    dyn_set_state(blended, depth_test, depth_write, alpha_test, q.effect, cutoff, c);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    if (BufInfo_Add(buf, outv, sizeof(RwVertex), 2, 0x10) < 0) return false;
    if (BufInfo_Add(buf, outuv, 2 * sizeof(float), 1, 2) < 0) return false;
    C3D_TexBind(0, &maps[c->tex].tex);
    C3D_DrawElements(GPU_TRIANGLES, s->index_count, C3D_UNSIGNED_SHORT, outi);
    dyn_calls++;
    dyn_fx_parts++;
    dyn_animated_fx += q.touched != 0;
    if (probe93_active && q.effect) worldprobe93_draw(d,mat);
    dyn_falloff_fx += falloff_on;
    dyn_palette_fx += !!(mat->flags & (OSK_MAT_PALETTE_COLOR | OSK_MAT_PALETTE_ALPHA));
    return true;
}

typedef struct { float pos[3], half; u8 col[4]; s16 rot[2]; u16 uv[4]; } DynSprite;
_Static_assert(sizeof(DynSprite) == 32, "particle instance size");

static u64 camera93_keys[3];
static unsigned camera93_sprites[3];
static void dyn_ptc_item(DynArena *a, const DynChoice *c, const OskAppFrame *f,
                         bool reject_zero, unsigned *remaining) {
    const OskDrawItem *d = c->d;
    const u8 *base = (const void *)(uintptr_t)d->mesh;
    const OskMeshHeader *h = (const OskMeshHeader *)base;
    const OskSubmesh *s = (const OskSubmesh *)(base + h->submesh_offset);
    const OskMaterial *mat = (const OskMaterial *)(base + h->material_offset) + s->material;
    const OskParticleDraw *pd = d->particles;
    if (!pd) return;
    const DynSprite *p = (const DynSprite *)pd->inst;
    DynFxMat q;
    dyn_fxmat_init(&q, h, 0, mat, &f->view);
    float sx = q.s.uv_scale[0] != 0.f ? q.s.uv_scale[0] : 1.f;
    float sy = q.s.uv_scale[1] != 0.f ? q.s.uv_scale[1] : 1.f;
    fx95_uv(c->tex, &sx, &sy, q.s.uv_offset);
    const float *view = f->view.view;
    float right[3] = {view[0], view[1], view[2]};
    float up[3] = {view[4], view[5], view[6]};
    /* particle_v: uModel rows are only the translation; row 0 x is the
     * brightness of thinned palette batches. */
    const float *w = d->world;
    float add[3] = {w ? w[3] : 0.f, w ? w[7] : 0.f, w ? w[11] : 0.f};
    float boost = w && w[0] > 0.001f ? w[0] : 1.f;
    unsigned first = dyn_ptc_v;
    /* Invisible instances still consume the original budget: don't uncover
     * later emitters when the frame already hit its sprite limit. */
    unsigned n = pd->count < *remaining ? pd->count : *remaining;
    *remaining -= n;
    for (u32 j = 0; j < n; j++, p++) {
        float cs = p->rot[0] * (1.f / 32767.f), sn = p->rot[1] * (1.f / 32767.f);
        float out[4];
        float pwp[3] = {p->pos[0] + add[0], p->pos[1] + add[1], p->pos[2] + add[2]};
        dyn_fx_shade(&q, pwp, p->col, d->tint, 1.f, out);
        if (boost > 1.f && q.pal_color) {
            if (c->blend_src == 6) { /* SRC_ALPHA, ONE: alpha carries the boost */
                float al = out[3] * boost;
                out[3] = al > 1.f ? 1.f : al;
            } else {
                for (int k = 0; k < 3; k++) {
                    float cc = out[k] * boost;
                    out[k] = cc > 1.f ? 1.f : cc;
                }
            }
        }
        if (reject_zero && out[3] == 0.f) continue;
        float u0 = p->uv[0] * (1.f / 65535.f), v0 = p->uv[1] * (1.f / 65535.f);
        float u1 = p->uv[2] * (1.f / 65535.f), v1 = p->uv[3] * (1.f / 65535.f);
        float pu[2] = {u0 * sx + q.s.uv_offset[0], u1 * sx + q.s.uv_offset[0]};
        float pv[2] = {1.f - (v0 * sy + q.s.uv_offset[1]), 1.f - (v1 * sy + q.s.uv_offset[1])};
        for (int r = 0; r < 4; r++) {
            int ui = (r == 1 || r == 2), vi = r >= 2;
            float lx = (ui ? 1.f : -1.f) * p->half;
            float ly = (vi ? -1.f : 1.f) * p->half;
            float rx = lx * cs - ly * sn;
            float ry = lx * sn + ly * cs;
            RwVertex *o = &a->ptc_v[dyn_ptc_v];
            for (int kk = 0; kk < 3; kk++)
                o->xyz[kk] = pwp[kk] + right[kk] * rx + up[kk] * ry;
            for (int kk = 0; kk < 4; kk++) o->rgba[kk] = out[kk];
            a->ptc_uv[dyn_ptc_v][0] = pu[ui];
            a->ptc_uv[dyn_ptc_v][1] = pv[vi];
            dyn_ptc_v++;
        }
    }
    unsigned sprites = (dyn_ptc_v - first) / 4;
    dyn_sprites += sprites;
    if (camera93_keys[0]) for (unsigned i=0;i<3;i++)
        if (mat->diffuse_key==camera93_keys[i]) camera93_sprites[i]+=sprites;
}

static void dyn_ptc_submit(DynArena *a, const DynChoice *c, unsigned first, bool reject_zero) {
    bool depth_test = !(c->through || c->no_ztest);
    dyn_set_state(true, depth_test, false, false, false, 0, c);
    /* Reject transparent texels after TEV, before framebuffer blending. */
    if (reject_zero) C3D_AlphaTest(true, GPU_GREATER, 0);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    if (BufInfo_Add(buf, a->ptc_v + first, sizeof(RwVertex), 2, 0x10) < 0) return;
    if (BufInfo_Add(buf, a->ptc_uv + first, 2 * sizeof(float), 1, 2) < 0) return;
    C3D_TexBind(0, fx95_texture(c->tex));
    C3D_DrawElements(GPU_TRIANGLES, (dyn_ptc_v - first) / 4 * 6, C3D_UNSIGNED_SHORT, a->ptc_idx);
    dyn_calls++;
}

static bool dyn_ptc_reads_alpha(const DynChoice *c) {
    return c->blend_src == 8 || c->blend_src == 9 || c->blend_dst == 8 || c->blend_dst == 9;
}

static void dyn_ptc_pass(DynArena *a, const OskAppFrame *f, bool through, unsigned *remaining) {
    /* Even an RGB no-op normally replaces framebuffer alpha. Keep those
     * writes if any remaining blended draw could read destination alpha. */
    bool keep_alpha = false;
    for (unsigned i = 0; i < dyn_ptc_count; i++)
        if (!through || dyn_ptc[i].through) keep_alpha |= dyn_ptc_reads_alpha(&dyn_ptc[i]);
    if (!through) for (unsigned i = 0; i < dyn_fx_count; i++)
        if (dyn_fx[i].through) keep_alpha |= dyn_ptc_reads_alpha(&dyn_fx[i]);

    /* Merge only adjacent equal states in the original back-to-front order.
     * Animation, palette, tint and UV transforms are baked per emitter. */
    unsigned first = dyn_ptc_v;
    const DynChoice *batch = NULL;
    bool reject_zero = false;
    for (unsigned i = dyn_ptc_count; i-- > 0 && *remaining;) {
        const DynChoice *c = &dyn_ptc[i];
        if (c->through != through) continue;
        if (batch && (fx95_batch(batch->tex) != fx95_batch(c->tex) ||
                      batch->blend_src != c->blend_src ||
                      batch->blend_dst != c->blend_dst || batch->no_ztest != c->no_ztest)) {
            if (dyn_ptc_v != first) dyn_ptc_submit(a, batch, first, reject_zero);
            first = dyn_ptc_v;
        }
        batch = c;
        reject_zero = !keep_alpha && c->blend_src == 6 && (c->blend_dst == 0 || c->blend_dst == 7);
        dyn_ptc_item(a, c, f, reject_zero, remaining);
    }
    if (dyn_ptc_v != first) dyn_ptc_submit(a, batch, first, reject_zero);
}

/* translucent=false: opaque/alpha-test skinned + effect meshes.
 * translucent=true : alpha-blended skinned/effect meshes, all particles and
 * trails, then depth-independent through-items on top. */
static struct {
    u64 prepare,skin,effects,flush;
    unsigned player,others,sprites,skin_v,fx_v,draws;
} dyn_cost93;
static void dyn_draw(const OskAppFrame *f, bool translucent) {
    if (!dyn_ready) return;
    DynArena *a;
    if (!dyn_frame_active) {
        if (translucent) return;
        dyn_bank ^= 1;
        skin_slot=0;
        skin_dirty_v=skin_dirty_i=skin_dirty_rgba=0;
        a = dyn_arena[dyn_bank];
        dyn_skin_nv = dyn_skin_ni = dyn_fx_nv = dyn_fx_ni = dyn_ptc_v = 0;
        dyn_frame_active = true;
    } else {
        a = dyn_arena[dyn_bank];
    }
    u64 start93=svcGetSystemTick(),split93;
    if (!translucent) {
        skin_plan_frame96(f);
        world_layout96(true);
        unsigned skin0 = dyn_skin_parts, fx0 = dyn_fx_parts;
        for (unsigned i = 0; i < dyn_skin_count && dyn_skin_parts - skin0 < DYN_SKIN_PARTS; i++) {
            const OskDrawItem *d = dyn_skin[i].d;
            if (d->pass == OSK_PASS_TRANSLUCENT || dyn_skin[i].through) continue;
            dyn_skin_item(a, &dyn_skin[i], f);
        }
        world_layout96(false);
        split93=svcGetSystemTick();
        for (unsigned i = 0; i < dyn_fx_count && dyn_fx_parts - fx0 < DYN_FX_PARTS; i++) {
            const OskDrawItem *d = dyn_fx[i].d;
            if (d->pass == OSK_PASS_TRANSLUCENT || dyn_fx[i].through) continue;
            dyn_fx_item(a, &dyn_fx[i], f);
        }
    } else {
        world_layout96(true);
        for (unsigned i = 0; i < dyn_skin_count; i++) {
            const OskDrawItem *d = dyn_skin[i].d;
            if (d->pass == OSK_PASS_TRANSLUCENT || dyn_skin[i].through)
                dyn_skin_item(a, &dyn_skin[i], f);
        }
        world_layout96(false);
        split93=svcGetSystemTick();
        /* dyn_fx/dyn_ptc hold opaque + translucent entries sorted near first;
         * draw translucent back-to-front (reverse) for correct blending. */
        for (unsigned i = dyn_fx_count; i-- > 0;) {
            const OskDrawItem *d = dyn_fx[i].d;
            if (d->pass == OSK_PASS_TRANSLUCENT && !dyn_fx[i].through)
                dyn_fx_item(a, &dyn_fx[i], f);
        }
        unsigned remaining = ctr95_preview_active()?0:DYN_PTC_SPRITES;
        dyn_ptc_pass(a, f, false, &remaining);
        for (unsigned i = dyn_fx_count; i-- > 0;) {
            if (dyn_fx[i].through) dyn_fx_item(a, &dyn_fx[i], f);
        }
        dyn_ptc_pass(a, f, true, &remaining);
    }
    u64 end93=svcGetSystemTick();
    dyn_cost93.skin+=split93-start93;
    dyn_cost93.effects+=end93-split93;
    if (translucent) {
        /* The only early FrameSplit is before both dynamic passes. Flush each
           written stream once before FrameEnd, not three IPC calls per part. */
#define DYN_FLUSH(field,n) do { if (n) GSPGPU_FlushDataCache(a->field,(n)*sizeof a->field[0]); } while (0)
        skin_slots[dyn_bank]=skin_slot;
        DYN_FLUSH(skin_v,dyn_skin_nv);
        if (skin_dirty_rgba) GSPGPU_FlushDataCache(a->skin_rgba+skin_first_rgba,
            (skin_dirty_rgba-skin_first_rgba)*sizeof a->skin_rgba[0]);
        if (skin_dirty_v) GSPGPU_FlushDataCache(a->skin_uv+skin_first_v,
            (skin_dirty_v-skin_first_v)*sizeof a->skin_uv[0]);
        if (skin_dirty_i) GSPGPU_FlushDataCache(a->skin_idx+skin_first_i,
            (skin_dirty_i-skin_first_i)*sizeof a->skin_idx[0]);
        DYN_FLUSH(fx_v,dyn_fx_nv);
        DYN_FLUSH(fx_uv,dyn_fx_nv);
        DYN_FLUSH(fx_idx,dyn_fx_ni);
        DYN_FLUSH(ptc_v,dyn_ptc_v);
        DYN_FLUSH(ptc_uv,dyn_ptc_v);
#undef DYN_FLUSH
        dyn_cost93.flush+=svcGetSystemTick()-end93;
        dyn_cost93.skin_v+=dyn_skin_nv;
        dyn_cost93.fx_v+=dyn_fx_nv;
        dyn_skin_total = dyn_skin_nv; dyn_fx_total = dyn_fx_nv; dyn_ptc_total = dyn_ptc_v;
        dyn_frame_active = false;
    }
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
}
