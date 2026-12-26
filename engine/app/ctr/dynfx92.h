/* Helper data for dynamic92.h: material animation, CPU palette ramps and
 * effect colour/alpha/falloff rules shared by fire, beams, spell FX and
 * particles on PICA200.
 *
 * The ordinary path uses only unit 0. The Maestro experiment samples a
 * second texture for vertex-driven RGB ramps. The palette textures are
 * still the original baked maps58 data: we read them from the same package and
 * cache 33 averaged colour rows plus the right-edge alpha (u=1) for each
 * palette.  That preserves per-vertex palette rows (vertex colour red selects
 * the row) and animated BaseColor without spending a texture read or VRAM. */
#ifndef OSK_CTR_DYNFX92_H
#define OSK_CTR_DYNFX92_H

#include <math.h>
#include <string.h>

#include <osk/mesh.h>

#include "common/draw.h"
#include "gfx/gfx_matanim.h"

#define DYN_PAL_ROWS 32u
#define DYN_PAL_SLOTS 64u

typedef struct {
    unsigned map_id, last_use;
    u8 valid, rgb;
    u16 w, h;
    float col[DYN_PAL_ROWS + 1u][3];
    float alpha[DYN_PAL_ROWS + 1u];
} DynPalRamp;

static DynPalRamp dyn_pal_ramp[DYN_PAL_SLOTS];
static unsigned dyn_pal_clock;

static void dyn_pal_begin(void) {
    if (++dyn_pal_clock == 0u) {
        for (unsigned i = 0; i < DYN_PAL_SLOTS; i++) dyn_pal_ramp[i].last_use = 0;
        dyn_pal_clock = 1;
    }
}

/* maps/map_hash/diffuse_slot/map_file come from land_gpu.h, which includes this
 * file after its map loader. */
static unsigned dyn_map_id(u64 key) {
    if (!key) return 0;
    unsigned id = map_hash[diffuse_slot(key)];
    return id && maps[id].key == key ? id : 0;
}

#include "fx95.h"

static const DynPalRamp *dyn_pal_get(u64 key) {
    if (!key) return NULL;
    unsigned id = dyn_map_id(key);
    if (!id) return NULL;
    if (fx95_entries && fx95_entries[id].palette)
        return &fx95_palettes[fx95_entries[id].palette-1];
    unsigned slot = 0, oldest = ~0u;
    for (unsigned i = 0; i < DYN_PAL_SLOTS; i++) {
        if (dyn_pal_ramp[i].map_id == id) {
            dyn_pal_ramp[i].last_use = dyn_pal_clock;
            return dyn_pal_ramp[i].valid ? &dyn_pal_ramp[i] : NULL;
        }
        if (dyn_pal_ramp[i].last_use < oldest) { oldest = dyn_pal_ramp[i].last_use; slot = i; }
    }
    DynPalRamp *r = &dyn_pal_ramp[slot];
    memset(r, 0, sizeof *r);
    r->map_id = id;
    r->last_use = dyn_pal_clock;
    const typeof(maps[0]) *m = &maps[id];
    u32 bytes = 2u * (u32)m->w * (u32)m->h;
    if (!m->w || !m->h || bytes > sizeof map_scratch96 || map_file.fd < 0) return NULL;
    if (m->packed || osk_file_read_at(&map_file, m->stream, map_scratch96, bytes) != (s64)bytes) return NULL;
    r->w = m->w;
    r->h = m->h;
    r->rgb = (u8)(m->rgb != 0);
    static const u8 sp[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    for (unsigned row = 0; row <= DYN_PAL_ROWS; row++) {
        unsigned py = m->h > 1 ? row * (m->h - 1u) / DYN_PAL_ROWS : 0u;
        unsigned acc[3] = {0, 0, 0}, aa = 0, n = 0;
        for (unsigned s = 0; s < 16u; s++) {
            unsigned px = m->w > 1 ? s * (m->w - 1u) / 15u : 0u;
            unsigned off = ((py >> 3) * (m->w >> 3) + (px >> 3)) * 64u +
                           sp[px & 7u] + 2u * sp[py & 7u];
            u16 v = map_scratch96[off];
            unsigned rr, gg, bb, al;
            if (m->rgb) {
                rr = (v >> 11) * 255u / 31u;
                gg = ((v >> 5) & 63u) * 255u / 63u;
                bb = (v & 31u) * 255u / 31u;
                al = 255u;
            } else {
                rr = (v >> 12) * 17u;
                gg = ((v >> 8) & 15u) * 17u;
                bb = ((v >> 4) & 15u) * 17u;
                al = (v & 15u) * 17u;
            }
            acc[0] += rr; acc[1] += gg; acc[2] += bb; n++;
            if (s == 15u) aa = al; /* right edge u = 1 */
        }
        for (int k = 0; k < 3; k++) r->col[row][k] = (float)acc[k] / (255.f * (float)n);
        r->alpha[row] = (float)aa * (1.f / 255.f);
    }
    r->valid = 1;
    return r;
}

/* Piecewise linear palette sample: row = y, averaged x for colour and x=1 for
 * alpha (base texture alpha supplies the x shape at draw time). */
static void dyn_pal_lookup(const DynPalRamp *r, float row, float out_rgb[3], float *out_a) {
    if (!r) {
        if (out_rgb) out_rgb[0] = out_rgb[1] = out_rgb[2] = 1.f;
        if (out_a) *out_a = 1.f;
        return;
    }
    if (row < 0.f) row = 0.f;
    else if (row > 1.f) row = 1.f;
    float f = row * (float)DYN_PAL_ROWS;
    unsigned i = (unsigned)f;
    if (i >= DYN_PAL_ROWS) i = DYN_PAL_ROWS - 1u;
    float t = f - (float)i;
    if (out_rgb)
        for (int k = 0; k < 3; k++)
            out_rgb[k] = r->col[i][k] + (r->col[i + 1u][k] - r->col[i][k]) * t;
    if (out_a) *out_a = r->alpha[i] + (r->alpha[i + 1u] - r->alpha[i]) * t;
}

/* Validated material animation table. Synthetic meshes keep their kind in
 * reserved[1] unless OSK_MESH_F_MATANIM is set, so the flag decides. */
static const OskMatAnimTable *dyn_matanim_table(const OskMeshHeader *h) {
    if (!(h->flags & OSK_MESH_F_MATANIM) || !h->reserved[1] || (h->reserved[1] & 15u)) return NULL;
    const OskMatAnimTable *t = (const OskMatAnimTable *)((const u8 *)h + h->reserved[1]);
    if (t->magic != OSK_MATANIM_MAGIC || t->version != OSK_MATANIM_VERSION) return NULL;
    if (t->material_count > h->material_count || t->track_count > 4096u || t->key_count > 65535u) return NULL;
    const OskMatAnimMaterial *mm = osk_matanim_materials(t);
    for (u32 i = 0; i < t->material_count; i++) {
        if (mm[i].material >= h->material_count || !mm[i].track_count ||
            mm[i].track_count > OSK_MATANIM_MAX_STATE_TRACKS ||
            (u32)mm[i].track_first + mm[i].track_count > t->track_count) return NULL;
    }
    const OskMatAnimTrack *tr = osk_matanim_tracks(t);
    for (u32 i = 0; i < t->track_count; i++) {
        if (tr[i].target >= OSK_MATANIM_TARGET_COUNT || !tr[i].key_count ||
            tr[i].key_count > OSK_MATANIM_MAX_KEYS ||
            (u32)tr[i].key_first + tr[i].key_count > t->key_count) return NULL;
    }
    return t;
}

/* Same evaluation as gfx_matanim.h osk_matanim_eval for the idle / no-state
 * clock, stopping at the state fields PICA uses. */
static void dyn_anim_eval(OskMatAnimState *st, const OskMeshHeader *h, unsigned mat_index,
                          const OskMaterial *m, float clock) {
    osk_matanim_state_init(st, m);
    const OskMatAnimTable *t = dyn_matanim_table(h);
    if (!t) return;
    const OskMatAnimMaterial *am = osk_matanim_find(t, mat_index);
    if (!am) return;
    const OskMatAnimTrack *tracks = osk_matanim_tracks(t) + am->track_first;
    const OskMatAnimKey *keys = osk_matanim_keys(t);
    const OskMatAnimTrack *left[OSK_MATANIM_TARGET_COUNT] = {0};
    u32 others = 0;
    for (u32 i = 0; i < am->track_count; i++) {
        const OskMatAnimTrack *tr = &tracks[i];
        if (!osk_matanim_in(tr, 0)) {
            const u32 near = tr->target < OSK_MATANIM_TARGET_COUNT
                           ? osk_matanim_before(2u, tr->state) : 0u;
            if (near && (!left[tr->target] ||
                         near > osk_matanim_before(2u, left[tr->target]->state))) {
                left[tr->target] = tr;
                others = 1;
            }
            continue;
        }
        f32 v[3];
        osk_matanim_value(tr, keys + tr->key_first, osk_matanim_time(tr, clock), v);
        osk_matanim_set(st, tr, v);
    }
    for (u32 k = 0; others && k < OSK_MATANIM_TARGET_COUNT; k++) {
        const OskMatAnimTrack *tr = left[k];
        if (!tr || (st->touched & (1u << k))) continue;
        f32 v[3];
        osk_matanim_value(tr, keys + tr->key_first, tr->stop, v);
        osk_matanim_set(st, tr, v);
    }
}

typedef struct {
    const OskMaterial *m;
    OskMatAnimState s;      /* rest material + this frame's animation tracks */
    u32 touched;
    int effect;
    int pal_color, pal_alpha;
    const DynPalRamp *pal;
    float emult;            /* effect BaseColor scale (or 1 when rest <= 0) */
    float er[3];            /* effect emissive rgb * emult */
    float falloff[4];       /* start cos, stop cos, start opacity, stop opacity */
    float lit_base[3];      /* weather Effect_Lighting colour (or 1) */
    float lit_inf;          /* LightingInfluence 0..1, 0 = off */
    const OskFrameView *view;
    unsigned cutoff;        /* animated alpha_ref, 0..255 */
} DynFxMat;

static void dyn_fxmat_init(DynFxMat *q, const OskMeshHeader *h, unsigned mat_index,
                           const OskMaterial *m, const OskFrameView *v) {
    memset(q, 0, sizeof *q);
    q->m = m;
    dyn_anim_eval(&q->s, h, mat_index, m, v->time_seconds);
    q->touched = q->s.touched;
    q->effect = (m->flags & OSK_MAT_EFFECT) || m->shader_class == OSK_SHADER_EFFECT;
    q->pal_color = q->effect && (m->flags & OSK_MAT_PALETTE_COLOR) && m->env_mask_key;
    q->pal_alpha = q->effect && (m->flags & OSK_MAT_PALETTE_ALPHA) && m->env_mask_key;
    if (q->pal_color || q->pal_alpha) q->pal = dyn_pal_get(m->env_mask_key);
    if (!q->pal) q->pal_color = q->pal_alpha = 0;
    float em = q->s.emissive[3];
    if (q->effect && !(q->touched & (1u << OSK_MATANIM_EMISSIVE_MULT)) && !(em > 0.f)) em = 1.f;
    if (em < 0.f) em = 0.f;
    q->emult = em;
    for (int k = 0; k < 3; k++) q->er[k] = q->s.emissive[k] * em;
    for (int k = 0; k < 4; k++) q->falloff[k] = q->s.falloff[k];
    q->view = v;
    for (int k = 0; k < 3; k++) q->lit_base[k] = 1.f;
    if (q->effect && (m->flags & OSK_MAT_EFFECT_LIT) && m->effect_lighting) {
        q->lit_inf = (float)m->effect_lighting * (1.f / 255.f);
        if (v->env_valid)
            for (int k = 0; k < 3; k++) q->lit_base[k] = v->effect_light[k];
    }
    float ar = q->s.alpha_ref;
    if (ar < 0.f) ar = 0.f;
    else if (ar > 255.f) ar = 255.f;
    q->cutoff = (unsigned)(ar + 0.5f);
}

static float dyn_fx_falloff(const DynFxMat *q, const float n[3], const float p[3],
                            const float cam[3]) {
    if (!q->effect || !(q->m->flags & OSK_MAT_EFFECT_FALLOFF)) return 1.f;
    float n2 = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
    float vx = p[0] - cam[0], vy = p[1] - cam[1], vz = p[2] - cam[2];
    float v2 = vx * vx + vy * vy + vz * vz;
    if (!(n2 > 1e-12f) || !(v2 > 1e-12f)) return 1.f;
    float ndv = fabsf((n[0] * vx + n[1] * vy + n[2] * vz) / sqrtf(n2 * v2));
    float cs = q->falloff[0], ce = q->falloff[1], so = q->falloff[2], eo = q->falloff[3];
    float d = cs - ce, fs;
    if (d > 1e-4f || d < -1e-4f) fs = (ndv - ce) / d;
    else fs = ndv >= cs ? 1.f : 0.f;
    if (fs < 0.f) fs = 0.f;
    else if (fs > 1.f) fs = 1.f;
    float ss = fs * fs * (3.f - 2.f * fs);
    return eo + (so - eo) * ss;
}

/* Effect_Lighting multiplier at a world position: weather colour plus the
 * frame's up-to-4 point lights (1 - saturate(d^2/r^2)), then lerp(1, lit,
 * LightingInfluence), as osk_effect_light / the _pl_v twins. */
static void dyn_fx_light(const DynFxMat *q, const float wp[3], float light[3]) {
    light[0] = light[1] = light[2] = 1.f;
    if (!(q->lit_inf > 0.f)) return;
    float lit[3] = {q->lit_base[0], q->lit_base[1], q->lit_base[2]};
    const OskFrameView *v = q->view;
    unsigned n = v->point_light_count;
    if (n > 4u) n = 4u;
    for (unsigned l = 0; l < n; l++) {
        const float *L = v->point_lights[l];
        float r = L[3];
        if (!(r > 1e-3f)) continue;
        float dx = L[0] - wp[0], dy = L[1] - wp[1], dz = L[2] - wp[2];
        float a = 1.f - (dx * dx + dy * dy + dz * dz) / (r * r);
        if (a <= 0.f) continue;
        lit[0] += L[4] * a;
        lit[1] += L[5] * a;
        lit[2] += L[6] * a;
    }
    for (int k = 0; k < 3; k++) light[k] = 1.f + (lit[k] - 1.f) * q->lit_inf;
}

/* Effect vertex colour/alpha after material animation, palette, falloff,
 * Effect_Lighting and external emittance (OskDrawItem.tint). */
static void dyn_fx_shade(const DynFxMat *q, const float wp[3], const u8 src[4],
                         const u8 *tint, float fade, float out[4]) {
    float tr = 1.f, tg = 1.f, tb = 1.f, ta = 1.f;
    if (tint && tint[3]) {
        tr = (float)tint[0] * (1.f / 255.f);
        tg = (float)tint[1] * (1.f / 255.f);
        tb = (float)tint[2] * (1.f / 255.f);
        ta = (float)tint[3] * (1.f / 255.f);
    }
    float sr = (float)src[0] * (1.f / 255.f);
    float sa = (float)src[3] * (1.f / 255.f);
    if (q->effect) {
        float light[3];
        dyn_fx_light(q, wp, light);
        if (q->pal_color && q->pal) {
            float row = sr * q->s.emissive[0] * tr;
            if (row < 0.f) row = 0.f;
            else if (row > 1.f) row = 1.f;
            float pc[3];
            dyn_pal_lookup(q->pal, row, pc, NULL);
            for (int k = 0; k < 3; k++) {
                float c = pc[k] * q->emult * light[k];
                out[k] = c < 0.f ? 0.f : (c > 1.f ? 1.f : c);
            }
        } else {
            float sc[3] = {(float)src[0] * (1.f / 255.f),
                           (float)src[1] * (1.f / 255.f),
                           (float)src[2] * (1.f / 255.f)};
            float tc[3] = {tr, tg, tb};
            for (int k = 0; k < 3; k++) {
                float c = sc[k] * q->er[k] * tc[k] * light[k];
                out[k] = c < 0.f ? 0.f : (c > 1.f ? 1.f : c);
            }
        }
        if (q->pal_alpha && q->pal) {
            float row = sa * q->s.alpha * ta * fade;
            if (row < 0.f) row = 0.f;
            else if (row > 1.f) row = 1.f;
            float pa;
            dyn_pal_lookup(q->pal, row, NULL, &pa);
            out[3] = pa < 0.f ? 0.f : (pa > 1.f ? 1.f : pa);
        } else {
            float a = sa * q->s.alpha * ta * fade;
            out[3] = a < 0.f ? 0.f : (a > 1.f ? 1.f : a);
        }
        return;
    }
    /* Non-effect fallback: only used if a caller asks for effect shade on a
     * lit skin material; matches the old vertex-colour path. */
    for (int k = 0; k < 3; k++) {
        float c = (float)src[k] * (1.f / 255.f) * (k == 0 ? tr : (k == 1 ? tg : tb));
        out[k] = c < 0.f ? 0.f : (c > 1.f ? 1.f : c);
    }
    float a = sa * ta * fade;
    out[3] = a < 0.f ? 0.f : (a > 1.f ? 1.f : a);
}

#endif
