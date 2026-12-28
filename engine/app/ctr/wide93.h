/* Test 93: 400x240 -> 800x240 horizontal upscale on the wide top screen.
 *
 * The scene is always rendered into the shared 256x512 RGBA8 VRAM texture
 * (low_tex / low_target): at the normal 240x400 viewport for full resolution
 * (the 400x240 logical image), or at the PICA-SR 192x320 viewport when
 * scale_scene is active. A full-target textured quad then samples that
 * region onto the 240x800 wide top target (800x240 landscape), so the GPU
 * performs the horizontal 2x bilinear stretch and keeps PICA-SR working in
 * its own subrect.
 *
 * wide93_requested is defined in land_gpu.h before play.h; settings/play can
 * flip it live. wide93_sync() is called once per frame before C3D_FrameBegin
 * and switches the top output target safely (waiting for the queued previous
 * frame before changing gfxSetWide). When the wide target cannot be created
 * or wide mode is unavailable, rendering falls back to the original 400x240
 * screen.top path (including PICA-SR).
 */
#define WIDE93_TRANSFER_FLAGS (GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | \
    GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))
enum {
    WIDE93_TEX_W = 256, WIDE93_TEX_H = 512,
    /* Full 400x240 scene, top-aligned in the POT render texture. */
    WIDE93_FULL_X = 0, WIDE93_FULL_Y = 112, WIDE93_FULL_W = 240, WIDE93_FULL_H = 400,
    /* Existing PICA-SR 192x320 viewport (320x192 landscape). */
    WIDE93_LOW_X = 0, WIDE93_LOW_Y = 192, WIDE93_LOW_W = 192, WIDE93_LOW_H = 320
};
typedef struct {
    RwVertex v[4];
    float uv_low[8];
    float uv_full[8];
} Wide93Blit;
static C3D_RenderTarget *wide93_top;
static Wide93Blit *wide93_blit;
static bool wide93_failed, wide93_active;
static bool wide93_log_pending;
static unsigned wide93_frames, wide93_fallback_frames, wide93_switches;
static aptHookCookie home93_cookie;
static bool home115_suspended;
static bool home116_bottom;
static void home93_event(APT_HookType event, void *unused);
extern void ctr_audio_power(APT_HookType event);

static void wide93_init(void) {
    home115_suspended=false;
    aptHook(&home93_cookie,home93_event,NULL);
    wide93_top = NULL;
    wide93_blit = NULL;
    wide93_failed = wide93_active = false;
    wide93_frames = wide93_fallback_frames = wide93_switches = 0;
    wide93_blit = linearAlloc(sizeof *wide93_blit);
    if (!wide93_blit) {
        wide93_failed = true;
        OSK_LOGI("CTR93 wide unavailable (vertex buffer), fallback 400x240");
        return;
    }
    for (int i = 0; i < 4; i++) {
        wide93_blit->v[i] = (RwVertex){{i & 1 ? 1.f : -1.f, i & 2 ? 1.f : -1.f, -.5f}, {1, 1, 1, 1}};
        wide93_blit->uv_full[i * 2] = (i & 1 ? WIDE93_FULL_X + WIDE93_FULL_W - .5f : WIDE93_FULL_X + .5f) / WIDE93_TEX_W;
        wide93_blit->uv_full[i * 2 + 1] = (i & 2 ? WIDE93_FULL_Y + WIDE93_FULL_H - .5f : WIDE93_FULL_Y + .5f) / WIDE93_TEX_H;
        wide93_blit->uv_low[i * 2] = (i & 1 ? WIDE93_LOW_X + WIDE93_LOW_W - .5f : WIDE93_LOW_X + .5f) / WIDE93_TEX_W;
        wide93_blit->uv_low[i * 2 + 1] = (i & 2 ? WIDE93_LOW_Y + WIDE93_LOW_H - .5f : WIDE93_LOW_Y + .5f) / WIDE93_TEX_H;
    }
    GSPGPU_FlushDataCache(wide93_blit, sizeof *wide93_blit);
}

/* Restore the normal 400x240 top output. Must run outside a frame: when the
 * linked target changes Citro3D drains the queued frame, and the previous
 * frame's display callback still sees the old gfxSetWide mode. */
static void wide93_disable(void) {
    if (!wide93_active) return;
    C3D_RenderTargetSetOutput(screen.top, GFX_TOP, GFX_LEFT, WIDE93_TRANSFER_FLAGS);
    gfxSetWide(false);
    wide93_active = false;
    wide93_log_pending=true;
    wide93_switches++;
    OSK_LOGI("CTR93 wide off: 400x240 target");
}

/* gfxInitDefault allocates two BGR8 buffers. consoleInit keeps those
   allocations but uses just one RGB565 buffer. Present the unused bank
   for HOME so both screens have the same capture format. The console's
   original pointer and contents must survive the round trip. */
static void home116_capture(bool enable) {
    if (enable==home116_bottom || !gspHasGpuRight()) return;
    if (enable) {
        if (gfxGetScreenFormat(GFX_BOTTOM)!=GSP_RGB565_OES) return;
        const u16 *src=(const void *)gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL);
        gfxSetDoubleBuffering(GFX_BOTTOM,true);
        gfxSetScreenFormat(GFX_BOTTOM,GSP_BGR8_OES);
        u8 *dst=gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL);
        for (unsigned i=0;i<320*240;i++) {
            unsigned p=src[i];
            dst[3*i]=(p&31)*255/31;
            dst[3*i+1]=((p>>5)&63)*255/63;
            dst[3*i+2]=(p>>11)*255/31;
        }
        GSPGPU_FlushDataCache(dst,320*240*3);
    } else {
        gfxSetScreenFormat(GFX_BOTTOM,GSP_RGB565_OES);
    }
    gfxScreenSwapBuffers(GFX_BOTTOM,false);
    if (!enable) gfxSetDoubleBuffering(GFX_BOTTOM,false);
    home116_bottom=enable;
    for (int i=0;i<4 && gspIsPresentPending(GFX_BOTTOM);i++) gspWaitForVBlank();
    OSK_LOGI("CTR116 HOME bottom format %d pending %d",gfxGetScreenFormat(GFX_BOTTOM),
             gspIsPresentPending(GFX_BOTTOM));
}

/* APT captures a 400-column image after the suspend callbacks. Hand it
 * a normal RGB8 framebuffer, including the actual LCD mode change at VBlank.
 * The next game frame re-enables wide output using the user's setting. */
static void home106_prepare(bool capture) {
    /* aptWaitForWakeUp sets ACTIVE even on WAKEUP_CANCEL. In that case
       HOME keeps GPU ownership and we never receive ONRESTORE. */
    if (home115_suspended || !aptIsActive() || !gspHasGpuRight()) {
        OSK_LOGI("CTR115 HOME skip display suspended %d active %d GPU %d closing %d",
                 home115_suspended,aptIsActive(),gspHasGpuRight(),aptShouldClose());
        return;
    }
    bool wide=wide93_active;
    /* Relinking drains the GX queue even on a slow frame. A VBlank by
       itself doesn't guarantee that the display transfer has finished. */
    if (wide) wide93_disable();
    else C3D_RenderTargetSetOutput(screen.top,GFX_TOP,GFX_LEFT,WIDE93_TRANSFER_FLAGS);
    for (int i=0;i<4 && gspIsPresentPending(GFX_TOP);i++) gspWaitForVBlank();
    if (wide) {
        /* Commit normal output to both LCD buffer slots before APT captures
           the screen. Never touch the next buffer while a swap is pending. */
        for (int bank=0;bank<2 && !gspIsPresentPending(GFX_TOP);bank++) {
            u8 *back=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,NULL,NULL);
            enum { column=240*3 };
            GSPGPU_InvalidateDataCache(back,800*column);
            for (int x=1;x<400;x++)
                memcpy(back+x*column,back+2*x*column,column);
            GSPGPU_FlushDataCache(back,400*column);
            gfxScreenSwapBuffers(GFX_TOP,false);
            for (int i=0;i<4 && gspIsPresentPending(GFX_TOP);i++) gspWaitForVBlank();
        }
    }
    if (capture) home116_capture(true);
    GSPGPU_CaptureInfo info={0};
    Result rc=GSPGPU_ImportDisplayCaptureInfo(&info);
    OSK_LOGI("CTR106 HOME GSP %08lx format %lx/%lx stride %lu/%lu pending %d SYSTEM free %lu KiB",
             (unsigned long)rc,(unsigned long)info.screencapture[0].format,(unsigned long)info.screencapture[1].format,
             (unsigned long)info.screencapture[0].framebuf_widthbytesize,
             (unsigned long)info.screencapture[1].framebuf_widthbytesize,
             (int)gspIsPresentPending(GFX_TOP),(unsigned long)osGetMemRegionFree(MEMREGION_SYSTEM)/1024);
}
static void cancel151(void);
static void home93_event(APT_HookType event, void *unused) {
    (void)unused;
    extern void ctr_files_home124(bool suspended);
    if (event==APTHOOK_ONRESTORE) {
        ctr_files_home124(false);
        atomic_store(&io158.paused,false);
    }
    if (event==APTHOOK_ONSUSPEND || event==APTHOOK_ONEXIT) atomic_store(&io158.paused,true);
    ctr_audio_power(event);
    if (event!=APTHOOK_ONSUSPEND && event!=APTHOOK_ONRESTORE) return;
    cancel151();
    if (event==APTHOOK_ONSUSPEND) {
        ctr_files_home124(true);
        home106_prepare(true);
    }
    else home116_capture(false);
    home115_suspended=event==APTHOOK_ONSUSPEND;
    OSK_LOGI("CTR93 HOME %s wide %d",event==APTHOOK_ONSUSPEND?"suspend":"restore",(int)gfxIsWide());
    osk_log_flush();
}

static bool wide93_sync(void) {
    if (!wide93_requested) {
        wide93_disable();
        return false;
    }
    if (wide93_failed || !low_target || !wide93_blit) {
        wide93_disable();
        wide93_fallback_frames++;
        return false;
    }
    if (!wide93_top) {
        OSK_LOGI("CTR108 VRAM before Wide %u KiB free",(unsigned)(vramSpaceFree()/1024));
        wide93_top = C3D_RenderTargetCreate(240, 800, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
        if (!wide93_top) {
            wide93_failed = true;
            wide93_fallback_frames++;
            OSK_LOGI("CTR93 wide unavailable (target alloc), fallback 400x240");
            return false;
        }
    }
    if (!wide93_active) {
        C3D_RenderTargetSetOutput(wide93_top, GFX_TOP, GFX_LEFT, WIDE93_TRANSFER_FLAGS);
        gfxSetWide(true);
        if (!gfxIsWide()) {
            C3D_RenderTargetSetOutput(screen.top, GFX_TOP, GFX_LEFT, WIDE93_TRANSFER_FLAGS);
            gfxSetWide(false);
            wide93_failed = true;
            wide93_fallback_frames++;
            OSK_LOGI("CTR93 wide unsupported, fallback 400x240");
            return false;
        }
        wide93_active = true;
        wide93_log_pending=true;
        wide93_switches++;
        OSK_LOGI("CTR93 wide on: 800x240 top");
        OSK_LOGI("CTR108 VRAM Wide %u KiB free",(unsigned)(vramSpaceFree()/1024));
    }
    return true;
}

/* Draw the 240x400 (or 192x320 PICA-SR) scene texture onto the 240x800 wide
 * target. The target keeps the 90-degree portrait framebuffer orientation;
 * stretching across its 800 rows is the horizontal 800x240 output. */
static bool foreground152;
static void scene151_blit(C3D_RenderTarget *target,const RwVertex *v,const void *uv,
                          const u16 *idx,unsigned count) {
    C3D_FrameDrawOn(target);
    C3D_CullFace(GPU_CULL_NONE);
    /* The fullscreen copy also initializes reversed depth for the hands.
       Reset on each copy so both outputs have identical self-occlusion. */
    if (foreground152) {
        C3D_DepthMap(true,0.f,0.f);
        C3D_DepthTest(true,GPU_ALWAYS,GPU_WRITE_ALL);
    } else C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_Mtx ortho;
    Mtx_Identity(&ortho);
    C3D_BindProgram(&screen.shader);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, screen.matrix, &ortho);
    C3D_TexBind(0, &low_tex);
    C3D_TexEnv *env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf, v, sizeof(RwVertex), 2, 0x10);
    BufInfo_Add(buf, uv, 8, 1, 2);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, 0, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
    if (idx) C3D_DrawElements(GPU_TRIANGLES,count,C3D_UNSIGNED_SHORT,idx);
    else C3D_DrawArrays(GPU_TRIANGLE_STRIP, 0, 4);
    if (foreground152) {
        C3D_DepthMap(true,-1.f,0.f);
        C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    }
}
static void scene93_blit(C3D_RenderTarget *target,bool low) {
    scene151_blit(target,wide93_blit->v,low?wide93_blit->uv_low:wide93_blit->uv_full,NULL,0);
}

static void wide93_shutdown(void) {
    aptUnhook(&home93_cookie);
    if (wide93_top) {
        C3D_RenderTargetDelete(wide93_top);
        wide93_top = NULL;
        wide93_active = false;
    }
    if (gfxIsWide()) gfxSetWide(false);
    if (wide93_blit) {
        linearFree(wide93_blit);
        wide93_blit = NULL;
    }
}
