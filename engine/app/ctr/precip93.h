/* Test 93: Skyrim's SPGD rain / snow precipitation on the PICA200 path.
 *
 * Included after exterior.h in land_gpu.h, so OskAppFrame, RwVertex, screen,
 * maps[], map_count, lookup_map(), linearMemAlign(), Mtx_* and the Citro3D
 * state helpers are already available.
 *
 * The engine's current renderer (gfx_weather.c + precip_v.cg/precip_f.cg) is
 * the reference: up to ten 1000-particle layers (a shaken 10x10x10 grid per
 * layer), falling with the record's gravity and drifting with the weather's
 * wind, wrapped in a box around the camera; rain is a streak along the
 * velocity, snow turns and swings by the record's rotation / swing, and both
 * sample one cell of the record's SPGD texture.  The PICA fixed-function
 * pipeline samples that texture additively (texture.rgb * texture.a *
 * layer opacity, depth tested, no depth write, no fog).
 *
 * Unlike the Vita renderer's 1000-quad layers, a 3DS linear-heap frame gets a
 * tiny fixed budget: two banks of 192 quads (768 vertices, 1152 indices) in
 * 60,160 bytes total, <= 64 KiB.  Candidates are walked deterministically
 * through the 1000 grid slots and the visible cap is filled round-robin by
 * layer weight.  This is deliberately smaller than Skyrim's 480 rain / 960
 * snow quads; the sky / geometry and weather state are unchanged.
 *
 * The engine resolves the current SPGD via sky-maps.patch. Its CTR handle
 * identifies the exact texture even when two records share particle settings.
 */
#ifndef OSK_CTR_PRECIP93_H
#define OSK_CTR_PRECIP93_H

#include <math.h>
#include <string.h>
#include <osk/records_ext.h>

#define P93_LAYERS 10u
#define P93_GRID 10u
#define P93_N (P93_GRID * P93_GRID * P93_GRID)
#define P93_QUADS 192u
#define P93_WIND 500.0f
#define P93_STREAK (1.0f / 15.0f)
#define P93_RAD (3.14159265f / 180.0f)

typedef struct __attribute__((aligned(128))) {
    RwVertex v[P93_QUADS * 4u];
    float uv[P93_QUADS * 4u][2];
    u16 idx[P93_QUADS * 6u];
    unsigned quads, map;
} P93Bank;

_Static_assert(2u * sizeof(P93Bank) <= 64u * 1024u, "precip93 double buffer <= 64 KiB");

static P93Bank *p93_banks;
static bool p93_ready, p93_prepared;
static unsigned p93_bank_index;
static unsigned p93_drawn;
static float p93_disp[3], p93_last_t = -1.0f, p93_spin;
static float p93_shift[P93_LAYERS][3];
static u32 p93_salt;
static bool p93_have_shift;

static float p93_clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

static float p93_wrap(float v, float b) {
    v = fmodf(v, b);
    return v < 0.0f ? v + b : v;
}

static u32 p93_mix(u32 x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float p93_rand(u32 seed, u32 lane) {
    const u32 h = p93_mix(seed + lane * 0x9e3779b9u);
    return (float)(h >> 8) * (1.0f / 16777216.0f);
}

static void p93_seed_shifts(u32 salt) {
    for (unsigned l = 0; l < P93_LAYERS; l++)
        for (unsigned a = 0; a < 3u; a++)
            p93_shift[l][a] = p93_rand(salt ^ 0x5bd1e995u, l * 4u + a);
}

/* Same projection/view convention as land_draw().  relative leaves out the
 * camera translation and the view translation column (camera-relative
 * coordinates), like the engine's view_proj * translate(cam_pos). */
static void p93_scene_mvp(const OskAppFrame *f, bool relative, C3D_Mtx *out) {
    C3D_Mtx projection, view;
    Mtx_PerspTilt(&projection, f->view.fov_y, C3D_AspectRatioTop,
                  f->interior ? 4.0f : 12.0f, 24000.0f, false);
    for (int i = 0; i < 4; i++) {
        const float *v = f->view.view + 4 * i;
        view.r[i] = FVec4_New(v[0], v[1], v[2], (relative && i < 3) ? 0.0f : v[3]);
    }
    if (relative) view.r[3] = FVec4_New(0.0f, 0.0f, 0.0f, 1.0f);
    Mtx_Multiply(out, &projection, &view);
}

static void p93_clip(const C3D_Mtx *m, const float p[3], float out[4]) {
    for (int r = 0; r < 4; r++) {
        const C3D_FVec *row = &m->r[r];
        out[r] = row->x * p[0] + row->y * p[1] + row->z * p[2] + row->w;
    }
}

static void precip93_shutdown(void) {
    if (p93_banks) {
        linearFree(p93_banks);
        p93_banks = NULL;
    }
    p93_ready = p93_prepared = false;
    p93_bank_index = 0;
    p93_last_t = -1.0f;
    p93_spin = 0.0f;
    memset(p93_disp, 0, sizeof p93_disp);
    p93_have_shift = false;
    p93_salt = 0;
}

static bool precip93_init(void) {
    precip93_shutdown();
    p93_banks = (P93Bank *)linearMemAlign(2u * sizeof(P93Bank), 128);
    if (!p93_banks) return false;
    memset(p93_banks, 0, 2u * sizeof(P93Bank));
    p93_ready = true;
    return true;
}

/* Before C3D_FrameBegin (after land_draw's ++epoch / reads=0): resolves the
 * texture through lookup_map(key) and fills the inactive linear bank. */
static void precip93_prepare(const OskAppFrame *f) {
    p93_prepared = false;
    if (!p93_ready || !p93_banks || !f) return;

    const float t = f->view.time_seconds;
    float dt = p93_last_t < 0.0f ? 0.0f : t - p93_last_t;
    if (dt < 0.0f || dt > 0.25f) dt = 0.0f;
    p93_last_t = t;

    if (f->interior || f->view.interior || f->view.local_map || f->view.world_map) return;
    const float precip = p93_clamp01(f->weather_precip);
    const float cover = p93_clamp01(f->weather_cover);
    const float box = f->weather_spgd[3];
    const float density = f->weather_spgd_type >= 0
        ? f->weather_spgd[4] * precip * (1.0f - cover) : 0.0f;
    if (f->weather_spgd_type < 0 || density < 0.004f || box < 1.0f || !f->weather_spgd_tex) return;

    const u64 key = sky_map_key(f->weather_spgd_tex);
    if (!key) return;
    const unsigned map = lookup_map(key);
    if (!map || map >= map_count || !maps[map].tex.data) return;

    const u32 salt = (u32)(key ^ (key >> 32)) ^
                     ((u32)f->weather_spgd_type * 0x9e3779b9u) ^
                     ((u32)(f->weather_spgd[8] * 16.0f) * 0x85ebca6bu) ^
                     (u32)(f->weather_spgd[9] * 16.0f);
    if (!p93_have_shift || salt != p93_salt) {
        p93_salt = salt;
        p93_seed_shifts(salt);
        p93_have_shift = true;
    }

    float wdx = f->weather_wind_dir[0], wdy = f->weather_wind_dir[1];
    const float wl = sqrtf(wdx * wdx + wdy * wdy);
    if (wl > 1e-4f) { wdx /= wl; wdy /= wl; }
    else { wdx = 1.0f; wdy = 0.0f; }
    const float wind = P93_WIND * p93_clamp01(f->weather_wind_speed);
    const float vel[3] = {wdx * wind, wdy * wind, -f->weather_spgd[0]};
    p93_spin = fmodf(p93_spin + f->weather_spgd[7] * P93_RAD * dt, 6.28318531f);
    for (int a = 0; a < 3; a++) p93_disp[a] = p93_wrap(p93_disp[a] + vel[a] * dt, box);

    float ahead[3], base[3];
    for (int a = 0; a < 3; a++) {
        ahead[a] = -f->view.view[8 + a] * 0.5f * box;
        base[a] = p93_wrap(p93_disp[a] - f->view.cam_pos[a] - ahead[a], box) / box;
    }

    C3D_Mtx mvp;
    p93_scene_mvp(f, true, &mvp);

    float weights[P93_LAYERS];
    unsigned layers = 0;
    float total_weight = 0.0f;
    for (unsigned n = 0; n < P93_LAYERS && density > (float)n; n++) {
        const float w = p93_clamp01(density - (float)n);
        weights[n] = w;
        total_weight += w;
        layers = n + 1u;
    }
    if (!layers || total_weight <= 0.0f) return;

    const int rain = f->weather_spgd_type == OSK_SPGD_RAIN;
    const float sx = f->weather_spgd[1], sy = f->weather_spgd[2];
    const unsigned nu = f->weather_spgd[5] >= 1.0f ? (unsigned)f->weather_spgd[5] : 1u;
    const unsigned nv = f->weather_spgd[6] >= 1.0f ? (unsigned)f->weather_spgd[6] : 1u;
    const float rot_range = f->weather_spgd[8] * P93_RAD;
    const float pr_swing = rain ? 0.0f : f->weather_spgd[9];
    const float spx = rain ? 1.0f : cosf(p93_spin);
    const float spy = rain ? 0.0f : sinf(p93_spin);
    const float spz = rain ? 1.0f : C3D_AspectRatioTop;
    static const float kx[4] = {1.0f, 1.0f, -1.0f, -1.0f};
    static const float ky[4] = {1.0f, -1.0f, -1.0f, 1.0f};
    static const u16 quad_idx[6] = {1, 0, 2, 2, 0, 3};

    const unsigned next = p93_bank_index ^ 1u;
    P93Bank *b = &p93_banks[next];
    b->quads = 0;
    b->map = map;
    const float inv_grid = 1.0f / (float)(P93_GRID - 1u);
    unsigned prev_target = 0, tries = 0;
    float acc = 0.0f;

    for (unsigned l = 0; l < layers && b->quads < P93_QUADS; l++) {
        acc += weights[l];
        unsigned target = (l + 1u == layers)
            ? P93_QUADS
            : (unsigned)((float)P93_QUADS * (acc / total_weight) + 0.5f);
        if (target > P93_QUADS) target = P93_QUADS;
        const unsigned want = target > prev_target ? target - prev_target : 0u;
        prev_target = target;
        unsigned made = 0;

        for (unsigned k = 0; k < P93_N && made < want && b->quads < P93_QUADS && tries < 2048u; k++) {
            tries++;
            const unsigned id = (k * 617u + l * 73u) % P93_N;
            const u32 seed = p93_salt ^ (u32)(id * 0x9e3779b1u) ^ (u32)(l * 0x85ebca6bu);
            float p[3];
            for (int a = 0; a < 3; a++) {
                const unsigned at = a == 0 ? id / (P93_GRID * P93_GRID)
                                  : a == 1 ? (id / P93_GRID) % P93_GRID
                                           : id % P93_GRID;
                p[a] = p93_wrap(((float)at + p93_rand(seed, (u32)a + 1u) - 0.5f) * inv_grid, 1.0f);
            }
            float rel[3];
            for (int a = 0; a < 3; a++) {
                const float e = p93_wrap(base[a] + p93_shift[l][a], 1.0f);
                const float u = p93_wrap(p[a] + e, 1.0f);
                rel[a] = (u - 0.5f) * box + ahead[a];
            }
            float cc[4];
            p93_clip(&mvp, rel, cc);
            if (cc[3] <= 0.05f) continue;
            const float nx = cc[0] / cc[3], ny = cc[1] / cc[3];
            if (nx < -1.8f || nx > 1.8f || ny < -1.8f || ny > 1.8f) continue;

            const float ang = (p93_rand(seed, 4u) - 0.5f) * rot_range;
            const float ca = cosf(ang), sa = sinf(ang);
            const float sw = p93_rand(seed, 5u);
            const float q0 = (float)lrintf((sw * ca * 0.5f + 0.5f) * 255.0f) * (1.0f / 255.0f);
            const float q1 = (float)lrintf((-sw * sa * 0.5f + 0.5f) * 255.0f) * (1.0f / 255.0f);
            const float ox = (q0 * 2.0f - 1.0f) * pr_swing;
            const float oy = (q1 * 2.0f - 1.0f) * pr_swing;
            const unsigned cu = (unsigned)(p93_rand(seed, 6u) * (float)nu) % nu;
            const unsigned cv = (unsigned)(p93_rand(seed, 7u) * (float)nv) % nv;

            RwVertex tv[4];
            float tuv[4][2];
            bool ok = true;
            for (unsigned ci = 0; ci < 4u; ci++) {
                const float x = kx[ci] * sx, y = ky[ci] * sy;
                const float cx = x * ca + y * sa;
                const float cy = y * ca - x * sa;
                float rc[3];
                if (rain) {
                    const float fct = 0.5f - 0.5f * cy;
                    for (int a = 0; a < 3; a++) rc[a] = rel[a] - vel[a] * P93_STREAK * fct;
                } else {
                    for (int a = 0; a < 3; a++) rc[a] = rel[a];
                }
                float clip[4];
                p93_clip(&mvp, rc, clip);
                clip[0] += cx * spx - cy * spy + ox * spx - oy * spy;
                clip[1] += (cx * spy + cy * spx) * spz + ox * spy + oy * spx;
                if (clip[3] <= 0.01f) { ok = false; break; }
                const float invw = 1.0f / clip[3];
                tv[ci].xyz[0] = clip[0] * invw;
                tv[ci].xyz[1] = clip[1] * invw;
                tv[ci].xyz[2] = clip[2] * invw;
                tv[ci].rgba[0] = tv[ci].rgba[1] = tv[ci].rgba[2] = 1.0f;
                tv[ci].rgba[3] = weights[l];
                tuv[ci][0] = (float)(cu + (kx[ci] > 0.0f ? 1u : 0u)) / (float)nu;
                const float vv = (float)(cv + (ky[ci] > 0.0f ? 1u : 0u)) / (float)nv;
                tuv[ci][1] = 1.0f - vv; /* surface.v.pica flips V once */
            }
            if (!ok) continue;

            const unsigned outq = b->quads;
            const unsigned vb = outq * 4u;
            memcpy(b->v + vb, tv, sizeof tv);
            memcpy(&b->uv[vb][0], tuv, sizeof tuv);
            u16 *ib = b->idx + outq * 6u;
            for (int j = 0; j < 6; j++) ib[j] = (u16)(vb + quad_idx[j]);
            b->quads++;
            made++;
        }
    }
    if (!b->quads) return;

    p93_bank_index = next;
    p93_prepared = true;
    GSPGPU_FlushDataCache(b->v, b->quads * 4u * sizeof(RwVertex));
    GSPGPU_FlushDataCache(b->uv, b->quads * 4u * 2u * sizeof(float));
    GSPGPU_FlushDataCache(b->idx, b->quads * 6u * sizeof(u16));
}

/* After the translucent / scene passes (before wide93_present / aim83):
 * submits the bank filled by prepare.  The surface vertex shader gets an
 * identity projection because the vertices are already NDC. */
static void precip93_draw(const OskAppFrame *f) {
    p93_drawn=0;
    if (!p93_ready || !p93_prepared || !p93_banks) return;
    p93_prepared = false;
    P93Bank *b = &p93_banks[p93_bank_index];
    if (!b->quads || !b->map || b->map >= map_count || !maps[b->map].tex.data) return;

    C3D_Mtx identity;
    Mtx_Identity(&identity);
    C3D_BindProgram(&screen.shader);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, screen.matrix, &identity);
    C3D_AttrInfo *attrs = C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attrs, 1, GPU_FLOAT, 4);
    AttrInfo_AddLoader(attrs, 2, GPU_FLOAT, 2);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_ONE, GPU_ZERO);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE0, 0, 0);
    C3D_TexEnvFunc(env, C3D_RGB, GPU_REPLACE);
    C3D_TexEnvSrc(env, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_TEXTURE0, 0);
    C3D_TexEnvFunc(env, C3D_Alpha, GPU_MODULATE);
    C3D_TexBind(0, &maps[b->map].tex);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    if (BufInfo_Add(buf, b->v, sizeof(RwVertex), 2, 0x10) >= 0 &&
        BufInfo_Add(buf, b->uv, 2 * sizeof(float), 1, 2) >= 0) {
        C3D_DrawElements(GPU_TRIANGLES, (int)(b->quads * 6u), C3D_UNSIGNED_SHORT, b->idx);
        p93_drawn=b->quads;
    }

    /* Leave the baseline state the scene expects after an additive pass. */
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_TEXTURE0, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    if (f) {
        C3D_Mtx mvp;
        p93_scene_mvp(f, false, &mvp);
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, screen.matrix, &mvp);
    }
}

#endif
