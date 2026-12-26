/* Test 93 replay probe: actual PICA draws of the original world-fire and
 * light-beam effect models.
 *
 * Included immediately before dynamic92.h, after land_gpu.h's map/screen
 * declarations.  The parent replay calls worldprobe93_draw(d, mat) after each
 * successful dyn FX mesh draw and worldprobe93_capture() after land_draw.
 *
 * Draws are identified by the original model's material-table keys (all five
 * texture keys in OskMaterial[] order) plus the stable OskMeshHeader geometry
 * fields, hashed with the same FNV-1a as osk_path_key().  The model key itself
 * is the original .nif path key.  This avoids matching spell/menu fire or
 * ordinary ambient mist that happen to share one texture key.
 *
 * Reported counters:
 *   worldprobe93_fire_draws, worldprobe93_beam_draws
 *       successful dyn FX mesh draws matching an original fire/beam model
 *   worldprobe93_fire_attempts, worldprobe93_beam_attempts
 *       worldprobe93_capture() calls made for a pending first picture
 *   worldprobe93_fire_captures, worldprobe93_beam_captures
 *       pictures saved (0 or 1)
 *   worldprobe93_fire_model_key, worldprobe93_beam_model_key
 *       original model path key of the first matched draw
 *   worldprobe93_fire_diffuse_key, worldprobe93_beam_diffuse_key
 *       original diffuse material key of the first matched draw
 *   worldprobe93_fire_palette_key, worldprobe93_beam_palette_key
 *       original env_mask/palette material key of the first matched draw
 * Booleans: worldprobe93_fire_pending, worldprobe93_beam_pending,
 *           worldprobe93_fire_saved, worldprobe93_beam_saved.
 */
#ifndef OSK_CTR_WORLDPROBE93_H
#define OSK_CTR_WORLDPROBE93_H

#include <string.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include "common/draw.h"

/* land_capture() is defined later in land_gpu.h. */
static bool land_capture(const char *path);

#define WORLDPROBE93_FIRE_PATH "sdmc:/fire93.bgr"
#define WORLDPROBE93_BEAM_PATH "sdmc:/beam93.bgr"

typedef struct {
    const char *path;    /* original model path (osk_path_key -> model key) */
    u64 key;             /* osk_path_key(path), for logging without a hash call */
    u64 sig;             /* original header/material key signature */
} WorldProbe93Model;

/* Signatures were computed from the original converted meshes. */
static const WorldProbe93Model worldprobe93_fire[] = {
    { "meshes/architecture/solitude/clutter/slighthousefire.nif", 0x4e06e503e8ea292dull, 0x138b68b05abc84e7ull },
    { "meshes/clutter/banners/tgtq04bannerburnfx.nif", 0x75f834fbaf82b7e3ull, 0xb1dad4522a81010cull },
    { "meshes/clutter/blacksmith/blacksmithforge01/blacksmithforge01.nif", 0x204929d90375d4caull, 0x66c47e4a163f8b75ull },
    { "meshes/clutter/giant/giantcampfire01burning.nif", 0x2e7c85be5b4e9c38ull, 0x1b057d741e314f81ull },
    { "meshes/clutter/giant/giantcampfire01burningnoland.nif", 0x467a2f3ebad61c1eull, 0xb6d356aaee4f7599ull },
    { "meshes/clutter/woodfires/campfire01burning.nif", 0x64abd33741bfd64aull, 0xb973a64102232072ull },
    { "meshes/clutter/woodfires/campfire01landburning.nif", 0x3b82965f94ad90c9ull, 0x601b1289c8d5ab1ull },
    { "meshes/clutter/woodfires/fireplacewood01burning.nif", 0x385d685d7c986a57ull, 0xcf0b1b885f1fcb46ull },
    { "meshes/effects/bfxfirevol01.nif", 0x51c9cbe67a0fdbdbull, 0x7c0a08aef615076aull },
    { "meshes/effects/fxfirewithembers01.nif", 0xb8b1b439e347414ull, 0xeb07f8e3fcd8e23ull },
    { "meshes/effects/fxfirewithembers01_cheap.nif", 0x643254d4b7f34f38ull, 0x64e8c28a3539ca04ull },
    { "meshes/effects/fxfirewithembers01_lite.nif", 0x5aa48b39f99c3557ull, 0x262b2d14213e828dull },
    { "meshes/effects/fxfirewithembers02.nif", 0x1f435b3756c4c919ull, 0x35ffabca938486d4ull },
    { "meshes/effects/fxfirewithembers02toggle.nif", 0x63e60baf500e1be1ull, 0x62e8b8d62f6b0645ull },
    { "meshes/effects/fxfirewithembers03.nif", 0x1c855a41dd30bebeull, 0xcce59a58fe097283ull },
    { "meshes/effects/fxfirewithemberslogs01.nif", 0x1a137ea652334d9full, 0xda13e77d8cca0e46ull },
    { "meshes/furniture/blacksmithforgemarker.nif", 0x71482e10d80983baull, 0xc5e337e9487cbfd8ull },
    { "meshes/furniture/blacksmithingskyforgemarker.nif", 0x4d9510043d765b5dull, 0x53e9776f373f6a93ull },
};

static const WorldProbe93Model worldprobe93_beam[] = {
    { "meshes/effects/ambient/fxambbeamdust01.nif", 0x5cea00b11bca8694ull, 0x526743aba28f908full },
    { "meshes/effects/ambient/fxambbeamdust02.nif", 0x70a240a4d45adb99ull, 0x58f23b1191f0ea36ull },
    { "meshes/effects/ambient/fxambbeamdust03.nif", 0x6de43faf5ac6d13eull, 0x624b6f117e98a751ull },
    { "meshes/effects/ambient/fxambbeamdust04.nif", 0x152b93b03c78f7bbull, 0xa78af2c23a7f3be7ull },
    { "meshes/effects/ambient/fxambbeamdustbig01.nif", 0xe29fed77457ec86ull, 0x50eab95be0c81006ull },
    { "meshes/effects/ambient/fxambbeamdustbig02.nif", 0x52f121dbe8c003c7ull, 0x3d957180e5d369c8ull },
    { "meshes/effects/ambient/fxambbeamdustbig03.nif", 0x7b9d02f989debd5cull, 0x8c7fac60926f7dfdull },
    { "meshes/effects/ambient/fxambbeamslowfog02.nif", 0x13d9e41f2f6700feull, 0x3bc4bdf1749f2a1ull },
    { "meshes/effects/ambient/fxambbeamslowfogbrt01.nif", 0x60f0f70884796c2dull, 0x4ccf43a00604dcb2ull },
    { "meshes/effects/ambient/fxambbeamslowfogbrt02.nif", 0xdcf88216b120f78ull, 0x3bc4bdf1749f2a1ull },
    { "meshes/effects/ambient/fxambbeamxbdust02.nif", 0x7f34ec88e6e70df3ull, 0xac87bb069d7045cull },
    { "meshes/effects/da09crystallightbeam01.nif", 0x52c4e0eee554f9ffull, 0xabfcfb8d77551a95ull },
    { "meshes/effects/fxhalldirscairnbeam.nif", 0x29a80f00d5bc80eaull, 0x709ddc75ac5472b0ull },
    { "meshes/effects/fxtg08nightingaleceremonybeams.nif", 0x1243745f49f10598ull, 0xc5a98104e4da0252ull },
    { "meshes/effects/mg07labyrinthianlightbeam.nif", 0xb6d5cb578f54ba6ull, 0xbb13e2f438824847ull },
    { "meshes/dungeons/dwemer/animated/observatory/fxdweobservatorymapbeam.nif", 0x753e40678e2c60d9ull, 0x9476852db0f82d4full },
    { "meshes/clutter/dawnbreakerpedestal/da09meridiastatuefx.nif", 0x67bb41ac55f89570ull, 0xad34ae5c0b16fe81ull },
};

static unsigned worldprobe93_fire_draws, worldprobe93_beam_draws;
static unsigned worldprobe93_fire_attempts, worldprobe93_beam_attempts;
static unsigned worldprobe93_fire_captures, worldprobe93_beam_captures;
static bool worldprobe93_fire_pending, worldprobe93_beam_pending;
static bool worldprobe93_fire_saved, worldprobe93_beam_saved;
static u64 worldprobe93_fire_model_key, worldprobe93_beam_model_key;
static u64 worldprobe93_fire_diffuse_key, worldprobe93_beam_diffuse_key;
static u64 worldprobe93_fire_palette_key, worldprobe93_beam_palette_key;

static u64 worldprobe93_feed_u32(u64 h, u32 v) {
    for (int i = 0; i < 4; i++) {
        h ^= (u8)(v >> (i * 8));
        h *= OSK_FNV64_PRIME;
    }
    return h;
}

static u64 worldprobe93_feed_u64(u64 h, u64 v) {
    for (int i = 0; i < 8; i++) {
        h ^= (u8)(v >> (i * 8));
        h *= OSK_FNV64_PRIME;
    }
    return h;
}

static u64 worldprobe93_feed_f32(u64 h, f32 v) {
    u32 bits;
    memcpy(&bits, &v, sizeof bits);
    return worldprobe93_feed_u32(h, bits);
}

/* Same field order and key order as the signatures in the tables above. */
static u64 worldprobe93_mesh_sig(const OskMeshHeader *m) {
    const u8 *base = (const u8 *)m;
    const OskMaterial *mats = (const OskMaterial *)(base + m->material_offset);
    u64 h = OSK_FNV64_OFFSET;
    h = worldprobe93_feed_u32(h, m->vertex_format);
    h = worldprobe93_feed_u32(h, m->vertex_count);
    h = worldprobe93_feed_u32(h, m->index_count);
    h = worldprobe93_feed_u32(h, m->submesh_count);
    h = worldprobe93_feed_u32(h, m->material_count);
    for (int i = 0; i < 3; i++) h = worldprobe93_feed_f32(h, m->pos_scale[i]);
    for (int i = 0; i < 3; i++) h = worldprobe93_feed_f32(h, m->pos_bias[i]);
    for (int i = 0; i < 3; i++) h = worldprobe93_feed_f32(h, m->bounds_min[i]);
    for (int i = 0; i < 3; i++) h = worldprobe93_feed_f32(h, m->bounds_max[i]);
    for (int i = 0; i < 4; i++) h = worldprobe93_feed_f32(h, m->sphere[i]);
    for (u32 i = 0; i < m->material_count; i++) {
        h = worldprobe93_feed_u64(h, mats[i].diffuse_key);
        h = worldprobe93_feed_u64(h, mats[i].normal_key);
        h = worldprobe93_feed_u64(h, mats[i].glow_key);
        h = worldprobe93_feed_u64(h, mats[i].env_key);
        h = worldprobe93_feed_u64(h, mats[i].env_mask_key);
    }
    return h;
}

static bool worldprobe93_match(const WorldProbe93Model *table, unsigned count, u64 sig,
                               const WorldProbe93Model **out) {
    for (unsigned i = 0; i < count; i++) {
        if (table[i].sig == sig) {
            *out = &table[i];
            return true;
        }
    }
    return false;
}

/* Invoked after each successful dyn FX mesh draw.  Counts real PICA draws of
 * original world-fire / light-beam models and arms the first-picture capture. */
static void worldprobe93_draw(const OskDrawItem *d, const OskMaterial *mat) {
    if (!d || !mat || !d->mesh || d->lod || d->bones || d->particles) return;
    const u8 *base = (const void *)(uintptr_t)d->mesh;
    const OskMeshHeader *h = (const OskMeshHeader *)base;
    if (h->magic != OSK_MESH_MAGIC || !h->material_count) return;
    const OskMaterial *mats = (const OskMaterial *)(base + h->material_offset);
    if (mat < mats || mat >= mats + h->material_count) return;
    const u64 sig = worldprobe93_mesh_sig(h);
    const WorldProbe93Model *hit = NULL;
    if (worldprobe93_match(worldprobe93_fire, (unsigned)(sizeof worldprobe93_fire / sizeof worldprobe93_fire[0]), sig, &hit)) {
        if (!worldprobe93_fire_draws) {
            worldprobe93_fire_model_key = hit->key;
            worldprobe93_fire_diffuse_key = mat->diffuse_key;
            worldprobe93_fire_palette_key = mat->env_mask_key;
        }
        worldprobe93_fire_draws++;
        if (!worldprobe93_fire_saved) worldprobe93_fire_pending = true;
        return;
    }
    if (worldprobe93_match(worldprobe93_beam, (unsigned)(sizeof worldprobe93_beam / sizeof worldprobe93_beam[0]), sig, &hit)) {
        if (!worldprobe93_beam_draws) {
            worldprobe93_beam_model_key = hit->key;
            worldprobe93_beam_diffuse_key = mat->diffuse_key;
            worldprobe93_beam_palette_key = mat->env_mask_key;
        }
        worldprobe93_beam_draws++;
        if (!worldprobe93_beam_saved) worldprobe93_beam_pending = true;
    }
}

/* Called after land_draw() in the replay: saves the first frame in which the
 * original world fire and the original light beam were actually drawn. */
static void worldprobe93_capture(void) {
    if (worldprobe93_fire_pending && !worldprobe93_fire_saved) {
        worldprobe93_fire_attempts++;
        if (land_capture(WORLDPROBE93_FIRE_PATH)) {
            worldprobe93_fire_saved = true;
            worldprobe93_fire_pending = false;
            worldprobe93_fire_captures++;
            OSK_LOGI("CTR93 worldprobe fire model %08lx%08lx diffuse %08lx%08lx palette %08lx%08lx draws %u capture %s",
                     (unsigned long)(worldprobe93_fire_model_key >> 32), (unsigned long)worldprobe93_fire_model_key,
                     (unsigned long)(worldprobe93_fire_diffuse_key >> 32), (unsigned long)worldprobe93_fire_diffuse_key,
                     (unsigned long)(worldprobe93_fire_palette_key >> 32), (unsigned long)worldprobe93_fire_palette_key,
                     worldprobe93_fire_draws, WORLDPROBE93_FIRE_PATH);
        }
    }
    if (worldprobe93_beam_pending && !worldprobe93_beam_saved) {
        worldprobe93_beam_attempts++;
        if (land_capture(WORLDPROBE93_BEAM_PATH)) {
            worldprobe93_beam_saved = true;
            worldprobe93_beam_pending = false;
            worldprobe93_beam_captures++;
            OSK_LOGI("CTR93 worldprobe beam model %08lx%08lx diffuse %08lx%08lx palette %08lx%08lx draws %u capture %s",
                     (unsigned long)(worldprobe93_beam_model_key >> 32), (unsigned long)worldprobe93_beam_model_key,
                     (unsigned long)(worldprobe93_beam_diffuse_key >> 32), (unsigned long)worldprobe93_beam_diffuse_key,
                     (unsigned long)(worldprobe93_beam_palette_key >> 32), (unsigned long)worldprobe93_beam_palette_key,
                     worldprobe93_beam_draws, WORLDPROBE93_BEAM_PATH);
        }
    }
}

#endif
