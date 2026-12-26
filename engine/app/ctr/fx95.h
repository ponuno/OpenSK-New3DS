/* Optional FX95 v1 sidecar. Included after dyn_map_id in dynfx92.h.
 * The atlas is immutable across frames and independent of the map LRU. */
#ifndef OSK_CTR_FX95_H
#define OSK_CTR_FX95_H

typedef struct { u16 x, y, w, h, palette; } Fx95Entry;
static Fx95Entry *fx95_entries;
static DynPalRamp *fx95_palettes;
static C3D_Tex fx95_page;
static float fx95_inv;

static u32 fx95_hash(u32 h, const void *buf, unsigned bytes) {
    const u8 *p = buf;
    while (bytes--) h = (h ^ *p++) * 16777619u;
    return h;
}

static u32 fx95_index_hash(void) {
    u32 count = map_count - 1;
    u32 h = fx95_hash(2166136261u, &count, 4);
    for (unsigned i = 1; i < map_count; ++i) {
        const typeof(*maps) *m = maps+i;
        u32 rgb = m->rgb;
        h = fx95_hash(h, &m->key, 8);
        h = fx95_hash(h, &m->offset, 4);
        h = fx95_hash(h, &m->w, 2);
        h = fx95_hash(h, &m->h, 2);
        h = fx95_hash(h, &rgb, 4);
    }
    return h;
}

static void fx95_shutdown(void) {
    if (fx95_page.data) C3D_TexDelete(&fx95_page);
    fx95_page = (C3D_Tex){0};
    free(fx95_entries);
    free(fx95_palettes);
    fx95_entries = NULL;
    fx95_palettes = NULL;
}

static bool fx95_decode(const u16 *p, unsigned side, unsigned nr, unsigned np) {
    for (unsigned i = 0; i < nr; ++i, p += 5) {
        unsigned id = p[0], x = p[1], y = p[2], w = p[3], h = p[4];
        if (!id || id >= map_count || maps[id].rgb || fx95_entries[id].w ||
            !x || !y || !w || !h || x+w >= side || y+h >= side ||
            w > side/8 || h > side/8 || w > maps[id].w || h > maps[id].h) return false;
        fx95_entries[id] = (Fx95Entry){x, y, w, h, 0};
    }
    for (unsigned i = 0; i < np; ++i) {
        unsigned id = *p++;
        if (!id || id >= map_count || fx95_entries[id].palette) return false;
        fx95_entries[id].palette = i+1;
        DynPalRamp *r = fx95_palettes+i;
        r->map_id = id;
        r->valid = 1;
        r->rgb = maps[id].rgb;
        r->w = maps[id].w;
        r->h = maps[id].h;
        for (unsigned j = 0; j <= DYN_PAL_ROWS; ++j, p += 4) {
            for (unsigned k = 0; k < 3; ++k) {
                if (p[k] > 4080) return false;
                r->col[j][k] = (float)p[k] / 4080.f;
            }
            if (p[3] > 255) return false;
            r->alpha[j] = (float)p[3] * (1.f / 255.f);
        }
    }
    return true;
}

static bool fx95_load(OskFile *f) {
    u32 head[7];
    if (osk_file_read_at(f, 0, head, sizeof head) != sizeof head ||
        memcmp(head, "FX95", 4) || head[1] != 1 || head[5] != fx95_index_hash()) return false;
    unsigned side = head[2], nr = head[3], np = head[4];
    if ((side != 256 && side != 512 && side != 1024) ||
        !nr || nr >= map_count || np > 128 || DYN_PAL_ROWS != 32) return false;
    unsigned bytes = 2*side*side, size = 10*nr + 266*np;
    /* Preserve headroom for the normal 5 MiB map cache. */
    if (f->size != sizeof head + size + bytes || linearSpaceFree() < bytes + 5u*1024*1024)
        return false;
    fx95_entries = calloc(map_count, sizeof *fx95_entries);
    fx95_palettes = calloc(np ? np : 1, sizeof *fx95_palettes);
    if (!fx95_entries || !fx95_palettes) return false;
    u16 *meta = malloc(size);
    if (!meta) return false;
    bool ok = osk_file_read_at(f, sizeof head, meta, size) == size &&
              fx95_decode(meta, side, nr, np);
    u32 hash = fx95_hash(2166136261u, head, 24);
    if (ok) hash = fx95_hash(hash, meta, size);
    free(meta);
    if (!ok || !C3D_TexInit(&fx95_page, side, side, GPU_RGBA4)) return false;
    if (osk_file_read_at(f, sizeof head + size, fx95_page.data, bytes) != bytes ||
        fx95_hash(hash, fx95_page.data, bytes) != head[6]) return false;
    C3D_TexSetFilter(&fx95_page, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&fx95_page, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    C3D_TexFlush(&fx95_page);
    fx95_inv = 1.f / side;
    OSK_LOGI("CTR95 FX atlas %u maps %u palettes %u", side, nr, np);
    return true;
}

static void fx95_init(void) {
    OskFile file;
    if (osk_file_open(&file, "sdmc:/3ds/OpenSK58/fx95.bin") != OSK_OK) return;
    if (!fx95_load(&file)) {
        fx95_shutdown();
        OSK_LOGI("CTR95 FX fallback");
    }
    osk_file_close(&file);
}

/* Tagged IDs exist only in the particle list. Reject animation/tiling that
 * could leave the rectangle; source instance UVs are unsigned normalized. */
static unsigned fx95_sprite(const OskMeshHeader *h, const OskMaterial *m) {
    if (!fx95_entries || (h->flags & OSK_MESH_F_MATANIM)) return 0;
    unsigned id = dyn_map_id(m->diffuse_key);
    if (!fx95_entries[id].w) return 0;
    for (int k = 0; k < 2; ++k) {
        float s = m->uv_scale[k];
        if (m->uv_offset[k] != 0.f || !(s == 0.f || s == 1.f || s == -1.f)) return 0;
    }
    return MAX_MAPS + id;
}

static unsigned fx95_batch(unsigned tex) {
    return tex > MAX_MAPS ? MAX_MAPS+1 : tex;
}

static C3D_Tex *fx95_texture(unsigned tex) {
    return tex > MAX_MAPS ? &fx95_page : &maps[tex].tex;
}

/* Compose once per emitter before the existing 1-v conversion. A negative
 * scale repeats [-1,0] onto [0,1], including both periodic edge samples. */
static void fx95_uv(unsigned tex, float *sx, float *sy, float uv[2]) {
    if (tex <= MAX_MAPS) return;
    const Fx95Entry *r = fx95_entries + (tex-MAX_MAPS);
    uv[0] = (r->x + (*sx < 0.f ? r->w : 0)) * fx95_inv;
    uv[1] = (r->y + (*sy < 0.f ? r->h : 0)) * fx95_inv;
    *sx *= r->w * fx95_inv;
    *sy *= r->h * fx95_inv;
}

#endif
