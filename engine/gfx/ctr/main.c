#include <3ds.h>
#include <citro3d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "scene.h"

extern u8 _binary_world_shbin_start[], _binary_world_shbin_end[];
extern u8 _binary_startup_shbin_start[], _binary_startup_shbin_end[];
typedef struct { float xyz[3], rgba[4]; } GpuVertex;
typedef struct {
    CtrBatch h;
    CtrVertex *source;
    GpuVertex *vertices;
    float (*uv)[2];
    u16 *indices;
    float depth;
} Draw;
static CtrScene scene;
static Draw draws[CTR_MAX_BATCHES], *visible[CTR_MAX_BATCHES];
static C3D_Tex textures[CTR_MAX_TEXTURES];
static shaderProgram_s program;
static int mvp;
static bool textured;
static const char *log_path = "sdmc:/OpenSK-boot.txt";

// Close after every checkpoint so the last message survives a GPU lockup.
static void log_stage(const char *msg) {
    FILE *log = fopen(log_path, msg[0] == '0' ? "w" : "a");
    if (log) {
        fprintf(log, "%s (linear free: %lu)\n", msg, (unsigned long)linearSpaceFree());
        fclose(log);
    }
}

static void checkpoint(const char *msg) {
    log_stage(msg);
    puts(msg);
    fflush(stdout);
    gfxFlushBuffers();
}

// Keep VBlank pacing separate from GPU completion during startup. Never
// release live GPU buffers on timeout; continue waiting for a late completion.
static void acquire_frame(void) {
    u32 top = C3D_FrameCounter(0), bottom = C3D_FrameCounter(1);
    u64 start = svcGetSystemTick();
    bool reported = false;
    while (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) {
        if (!reported && svcGetSystemTick() - start > 3ULL * SYSCLOCK_ARM11) {
            char msg[80];
            snprintf(msg, sizeof(msg), "TIMEOUT: GPU queue, VBlank %lu/%lu",
                     (unsigned long)(C3D_FrameCounter(0)-top),
                     (unsigned long)(C3D_FrameCounter(1)-bottom));
            log_stage(msg);
            reported = true;
        }
        svcSleepThread(1000000);
    }
    if (reported) log_stage("Queue recovered");
}

static shaderProgram_s startup;
static DVLB_s *startup_shader;
static float *startup_vbo;
static bool startup_bound;

static bool display_test(C3D_RenderTarget *target) {
    static const float points[] = {200,200,.5f, 100,40,.5f, 300,40,.5f};
    startup_shader = DVLB_ParseFile((u32 *)_binary_startup_shbin_start,
        _binary_startup_shbin_end - _binary_startup_shbin_start);
    if (!startup_shader || R_FAILED(shaderProgramInit(&startup))) return false;
    startup_bound = true;
    if (R_FAILED(shaderProgramSetVsh(&startup, &startup_shader->DVLE[0]))) return false;
    C3D_BindProgram(&startup);
    int loc = shaderInstanceGetUniformLocation(startup.vertexShader, "projection");
    startup_vbo = linearAlloc(sizeof(points));
    if (loc < 0 || !startup_vbo) return false;
    memcpy(startup_vbo, points, sizeof(points));
    GSPGPU_FlushDataCache(startup_vbo, sizeof(points));
    C3D_AttrInfo *attrs = C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs, 0, GPU_FLOAT, 3);
    AttrInfo_AddFixed(attrs, 1);
    C3D_FixedAttribSet(1, 1, 1, 1, 1);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    if (BufInfo_Add(buf, startup_vbo, 3*sizeof(float), 1, 0) < 0) return false;
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, 0, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    C3D_Mtx projection;
    Mtx_OrthoTilt(&projection, 0, 400, 0, 240, 0, 1, true);
    acquire_frame();
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, 0x1265b0ff, 0);
    C3D_FrameDrawOn(target);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, loc, &projection);
    C3D_DrawArrays(GPU_TRIANGLES, 0, 3);
    C3D_FrameEnd(GX_CMDLIST_FLUSH);
    log_stage("2a Simple triangle submitted");
    acquire_frame();
    C3D_FrameEnd(GX_CMDLIST_FLUSH);
    checkpoint("2b Simple triangle complete");
    return true;
}

// The startup shader has no texture output. In this mode sample the tiled
// diffuse map at each vertex and let the rasterizer interpolate the colors.
static unsigned texel(float coord, unsigned size, bool repeat) {
    float t = repeat ? coord - floorf(coord) : fmaxf(0, fminf(1, coord));
    return t >= 1 ? size - 1 : (unsigned)(t * size);
}

static u16 diffuse(const CtrBatch *h, const float uv[2]) {
    static const unsigned spread[] = {0, 1, 4, 5, 16, 17, 20, 21};
    const C3D_Tex *t = &textures[h->texture];
    unsigned x = texel(uv[0], t->width, h->clamp & 2);
    unsigned y = texel(uv[1], t->height, h->clamp & 1);
    unsigned tile = (y / 8 * (t->width / 8) + x / 8) * 64;
    return ((const u16 *)t->data)[tile + spread[x % 8] + 2 * spread[y % 8]];
}

static void relight(float angle) {
    const float x = .6f*cosf(angle), y = .6f*sinf(angle);
    for (u32 i = 0; i < scene.batches; ++i) {
        Draw *d = draws + i;
        for (u32 j = 0; j < d->h.vertices; ++j) {
            const CtrVertex *v = d->source + j;
            GpuVertex *out = d->vertices + j;
            float dot = x*v->normal[0] + y*v->normal[1] + .8f*v->normal[2];
            float direct = .33f*fmaxf(0, dot);
            u16 color = textured ? 0xffff : diffuse(&d->h, v->uv);
            for (int k = 0; k < 3; ++k) {
                out->xyz[k] = v->xyz[k];
                float channel = ((color >> (12 - 4*k)) & 15) / 15.f;
                out->rgba[k] = channel * fminf(1, v->light[k]/255.f + direct);
            }
            out->rgba[3] = (color & 15) / 15.f;
        }
        GSPGPU_FlushDataCache(d->vertices, d->h.vertices * sizeof(GpuVertex));
    }
}

static void wait_exit(void) {
    puts("START: exit");
    gfxFlushBuffers();
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
}

static bool load(FILE *f) {
    if (!f || fread(&scene, sizeof(scene), 1, f) != 1 || scene.magic != CTR_MAGIC ||
        !scene.textures || !scene.batches || scene.textures > CTR_MAX_TEXTURES ||
        scene.batches > CTR_MAX_BATCHES) return false;
    checkpoint("5 Loading textures");
    for (u32 i = 0; i < scene.textures; ++i) {
        u32 w, h;
        C3D_Tex *t = &textures[i];
        if (!fread(&w, 4, 1, f) || !fread(&h, 4, 1, f) || w < 8 || h < 8 ||
            w > 128 || h > 128 || (w & (w-1)) || (h & (h-1)) ||
            !C3D_TexInit(t, w, h, GPU_RGBA4) || !fread(t->data, w*h*2, 1, f)) return false;
        C3D_TexSetFilter(t, GPU_LINEAR, GPU_LINEAR);
        C3D_TexFlush(t);
    }
    checkpoint("6 Loading geometry");
    for (u32 i = 0; i < scene.batches; ++i) {
        Draw *d = draws + i;
        CtrBatch *h = &d->h;
        if (!fread(h, sizeof(*h), 1, f) || !h->vertices || h->vertices > 65535 ||
            !h->indices || h->indices > 3000000 || h->indices % 3 || h->texture >= scene.textures)
            return false;
        d->source = malloc(h->vertices * sizeof(CtrVertex));
        d->vertices = linearMemAlign(h->vertices * sizeof(GpuVertex), 128);
        d->uv = linearAlloc(h->vertices * sizeof(*d->uv));
        d->indices = linearAlloc(h->indices * sizeof(u16));
        if (!d->source || !d->vertices || !d->uv || !d->indices || !fread(d->source, h->vertices * sizeof(CtrVertex), 1, f)
            || !fread(d->indices, h->indices * sizeof(u16), 1, f)) return false;
        for (u32 j = 0; j < h->indices; ++j) if (d->indices[j] >= h->vertices) return false;
        for (u32 j = 0; j < h->vertices; ++j)
            memcpy(d->uv[j], d->source[j].uv, sizeof(*d->uv));
        GSPGPU_FlushDataCache(d->uv, h->vertices * sizeof(*d->uv));
        GSPGPU_FlushDataCache(d->indices, h->indices * sizeof(u16));
    }
    relight(0);
    return true;
}

static void release(void) {
    for (int i = 0; i < CTR_MAX_BATCHES; ++i) {
        free(draws[i].source);
        if (draws[i].vertices) linearFree(draws[i].vertices);
        if (draws[i].uv) linearFree(draws[i].uv);
        if (draws[i].indices) linearFree(draws[i].indices);
    }
    for (int i = 0; i < CTR_MAX_TEXTURES; ++i)
        if (textures[i].data) C3D_TexDelete(&textures[i]);
}

static int far_first(const void *a, const void *b) {
    float x = (*(Draw *const *)a)->depth, y = (*(Draw *const *)b)->depth;
    return (x < y) - (x > y);
}

static void bind_vertices(const Draw *d) {
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf, d->vertices, sizeof(GpuVertex), 2, 0x10);
    if (textured) BufInfo_Add(buf, d->uv, sizeof(*d->uv), 1, 2);
}

static void set_mode(bool use_texture) {
    textured = use_texture;
    shaderProgram_s *active = textured ? &program : &startup;
    C3D_BindProgram(active);
    mvp = shaderInstanceGetUniformLocation(active->vertexShader, "projection");
    C3D_AttrInfo *attrs = C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attrs, 1, GPU_FLOAT, 4);
    if (textured) AttrInfo_AddLoader(attrs, 2, GPU_FLOAT, 2);
    else C3D_TexBind(0, NULL);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, textured ? GPU_TEXTURE0 : 0, 0);
    C3D_TexEnvFunc(env, C3D_Both, textured ? GPU_MODULATE : GPU_REPLACE);
    C3D_CullFace(GPU_CULL_NONE);
}

static void render(C3D_FVec eye, float yaw, float pitch, unsigned stage, int *calls, int *tris) {
    C3D_FVec forward = FVec3_New(sinf(yaw)*cosf(pitch), cosf(yaw)*cosf(pitch), sinf(pitch));
    C3D_FVec right = FVec3_New(cosf(yaw), -sinf(yaw), 0);
    C3D_FVec up = FVec3_Cross(right, forward);
    C3D_Mtx projection, view, matrix;
    Mtx_PerspTilt(&projection, C3D_AngleFromDegrees(65), C3D_AspectRatioTop, 2, 6000, false);
    Mtx_LookAt(&view, eye, FVec3_Add(eye, forward), up, false);
    Mtx_Multiply(&matrix, &projection, &view);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, mvp, &matrix);
    int n = 0, opaque = 0;
    for (u32 i = 0; i < scene.batches; ++i) {
        Draw *d = draws + i;
        float *p = d->h.center, r = d->h.radius;
        C3D_FVec v = FVec3_Subtract(FVec3_New(p[0], p[1], p[2]), eye);
        float z = d->depth = FVec3_Dot(v, forward);
        // Conservative sphere against the six planes of the 65 degree top-screen view.
        if (z+r < 2 || z-r > 6000 || fabsf(FVec3_Dot(v, right)) > 1.07f*z + 1.47f*r ||
            fabsf(FVec3_Dot(v, up)) > .64f*z + 1.19f*r) continue;
        visible[n++] = d;
        if (!d->h.blend) ++opaque;
    }
    // The converter puts all opaque draws first, sorted by material.
    qsort(visible + opaque, n - opaque, sizeof(*visible), far_first);
    if (stage < 2 && n > 1) n = 1;
    if (stage == 2 && n > 16) n = 16;
    *calls = n;
    *tris = 0;
    for (int i = 0; i < n; ++i) {
        Draw *d = visible[i];
        CtrBatch *h = &d->h;
        if (!i || i == opaque) {
            C3D_DepthTest(true, GPU_GREATER, h->blend ? GPU_WRITE_COLOR : GPU_WRITE_ALL);
            C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, h->blend ? GPU_SRC_ALPHA : GPU_ONE,
                           h->blend ? GPU_ONE_MINUS_SRC_ALPHA : GPU_ZERO, GPU_ONE, GPU_ZERO);
        }
        C3D_AlphaTest(h->cutoff != 0, GPU_GEQUAL, h->cutoff);
        if (textured) {
            C3D_Tex *t = textures + h->texture;
            C3D_TexSetWrap(t, h->clamp & 2 ? GPU_REPEAT : GPU_CLAMP_TO_EDGE,
                             h->clamp & 1 ? GPU_REPEAT : GPU_CLAMP_TO_EDGE);
            C3D_TexBind(0, t);
        }
        bind_vertices(d);
        u32 count = stage == 0 ? 3 : h->indices;
        C3D_DrawElements(GPU_TRIANGLES, count, C3D_UNSIGNED_SHORT, d->indices);
        *tris += count / 3;
    }
}

static float axis(int v) { return abs(v) < 14 ? 0 : v / 156.f; }

int main(void) {
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, NULL);
    puts("OpenSK / hardware test 6");
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
    checkpoint("0 OpenSK test 6");
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) {
        checkpoint("ERROR: C3D_Init");
        wait_exit();
        gfxExit();
        return 1;
    }
    checkpoint("1 Creating target");
    C3D_RenderTarget *target = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    bool ready = false;
    DVLB_s *shader = NULL;
    if (!target) { checkpoint("ERROR: target"); goto failed; }
    C3D_RenderTargetSetOutput(target, GFX_TOP, GFX_LEFT, GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8)
        | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
    checkpoint("2 Testing fixed color");
    if (!display_test(target)) {
        checkpoint("ERROR: display test");
        goto failed;
    }
    checkpoint("3 Opening scene");
    FILE *f = fopen("sdmc:/3ds/OpenSK/scene.bin", "rb");
    bool mounted = false;
    if (!f) {
        mounted = R_SUCCEEDED(romfsInit());
        if (mounted) f = fopen("romfs:/scene.bin", "rb");
        checkpoint("4 RomFS scene");
    } else checkpoint("4 SD scene");
    if (f) setvbuf(f, NULL, _IOFBF, 32768);
    bool loaded = f && load(f);
    if (!f) checkpoint("ERROR: scene.bin not found");
    else if (!loaded) checkpoint("ERROR: scene data or memory");
    if (f) fclose(f);
    if (mounted) romfsExit();
    if (!loaded) goto failed;
    checkpoint("7 Loading shader");
    shader = DVLB_ParseFile((u32 *)_binary_world_shbin_start,
                            _binary_world_shbin_end - _binary_world_shbin_start);
    if (!shader || R_FAILED(shaderProgramInit(&program))) {
        checkpoint("ERROR: shader init");
        goto failed;
    }
    if (R_FAILED(shaderProgramSetVsh(&program, &shader->DVLE[0]))) {
        checkpoint("ERROR: vertex shader");
        shaderProgramFree(&program);
        goto failed;
    }
    set_mode(false);
    if (mvp < 0 || shaderInstanceGetUniformLocation(program.vertexShader, "projection") < 0) {
        checkpoint("ERROR: projection uniform");
        shaderProgramFree(&program);
        goto failed;
    }
    ready = true;
    static const char *probes[] = {
        "8a Scene triangle", "8b One batch", "8c 16 batches", "8d Full scene"
    };
    enum { PROBES = sizeof(probes)/sizeof(probes[0]) };
    unsigned boot_frames = 0;
    float yaw = 0, pitch = 0, angle = 0;
    C3D_FVec eye = FVec3_New(0, 0, 0);
    bool reset = true;
    u64 last = osGetTime(), sample = last;
    int frames = 0;
    while (aptMainLoop()) {
        hidScanInput();
        u32 keys = hidKeysHeld(), down = hidKeysDown();
        if (down & KEY_START) break;
        u64 now = osGetTime();
        float dt = fminf(.1f, (now-last)*.001f);
        last = now;
        if (reset || (down & KEY_A)) {
            yaw = scene.yaw + M_PI;
            pitch = 0;
            eye = FVec3_New(scene.eye[0]+96*sinf(yaw), scene.eye[1]+96*cosf(yaw), scene.eye[2]);
            reset = false;
        }
        circlePosition c, stick;
        hidCircleRead(&c);
        hidCstickRead(&stick);
        yaw += dt*2*(axis(stick.dx) + !!(keys & KEY_DRIGHT) - !!(keys & KEY_DLEFT));
        pitch += dt*2*(axis(stick.dy) + !!(keys & KEY_DUP) - !!(keys & KEY_DDOWN));
        pitch = fminf(1.5f, fmaxf(-1.5f, pitch));
        eye.x += dt*260*(axis(c.dy)*sinf(yaw) + axis(c.dx)*cosf(yaw));
        eye.y += dt*260*(axis(c.dy)*cosf(yaw) - axis(c.dx)*sinf(yaw));
        eye.z += dt*180*(!!(keys & KEY_R) - !!(keys & KEY_L));
        if (boot_frames <= PROBES) log_stage("   acquiring frame");
        acquire_frame();
        if ((down & KEY_Y) && boot_frames > PROBES) {
            set_mode(!textured);
            log_stage(textured ? "Y: hardware textures" : "Y: vertex colors");
            boot_frames = 0;
            relight(angle);
        } else if (down & KEY_X) {
            angle += M_PI / 4;
            relight(angle);
        }
        // FrameBegin synchronizes with the preceding submission. Log before
        // sending commands so a GPU hang cannot hide the failing stage.
        if (boot_frames && boot_frames <= PROBES) log_stage("   next frame acquired");
        if (boot_frames < PROBES) checkpoint(probes[boot_frames]);
        if (boot_frames == PROBES) {
            checkpoint(textured ? "9 Textures running" : "9 Vertex colors running");
            consoleClear();
            printf("OpenSK / test 6   %s\n\nCircle: move   C-stick/D-pad: look\nL/R: height    A: reset   X: light\nY: textures    START: exit\n",
                   textured ? "Textures" : "Vertex colors");
        }
        C3D_RenderTargetClear(target, C3D_CLEAR_ALL, 0x181420ff, 0);
        C3D_FrameDrawOn(target);
        int calls = 1, tris = 1;
        render(eye, yaw, pitch, boot_frames, &calls, &tris);
        if (boot_frames < PROBES) log_stage("   commands built");
        C3D_FrameEnd(GX_CMDLIST_FLUSH);
        if (boot_frames < PROBES) log_stage("   submitted");
        if (boot_frames <= PROBES) ++boot_frames;
        ++frames;
        if (boot_frames > PROBES && now - sample >= 500) {
            printf("\x1b[7;1H%5.1f FPS    CPU %5.2f GPU %5.2f ms\n%4d draws   %7d triangles\n",
                frames*1000.f/(now-sample), C3D_GetProcessingTime(), C3D_GetDrawingTime(), calls, tris);
            sample = now;
            frames = 0;
        }
    }
    acquire_frame();
    C3D_FrameEnd(GX_CMDLIST_FLUSH);
    shaderProgramFree(&program);
failed:
    if (!ready) wait_exit();
    release();
    if (startup_vbo) linearFree(startup_vbo);
    if (startup_bound) shaderProgramFree(&startup);
    if (startup_shader) DVLB_Free(startup_shader);
    if (shader) DVLB_Free(shader);
    C3D_Fini();
    gfxExit();
    return ready ? 0 : 1;
}
