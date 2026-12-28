/* CTR boot frontend and persisted options (Test 93).
 *
 * The two PICA framebuffers are drawn directly before Citro3D starts:
 *   top    400x240 BGR8   (raw 240-column transposed layout)
 *   bottom 320x240 RGB565 (raw 240-column transposed layout, console format)
 *
 * Included from play.h after panel83.h and movie84.h, so the shared DejaVu
 * atlas (g_font_*) and the large serif title atlas (title86_*) are in scope.
 * Everything is static and single-threaded; the menu runs on the game thread
 * before osk_app_init/play56.
 *
 * wide93_requested is owned by the wide-screen integration (it defines the
 * global before play.h); this unit only declares and updates it.
 */
#ifndef OSK_CTR_FRONTEND93_H
#define OSK_CTR_FRONTEND93_H

#include <3ds.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/app.h"
#include "core/log.h"
#include "ui/ui.h"

extern bool wide93_requested;

#define FE93_TOP_W 400
#define FE93_TOP_H 240
#define FE93_BOT_W 320
#define FE93_BOT_H 240
#define FE93_TOP_BYTES ((size_t)FE93_TOP_W * FE93_TOP_H * 3)
#define FE93_BOT_BYTES ((size_t)FE93_BOT_W * FE93_BOT_H * 2)
#define FE93_CFG_PATH "sdmc:/3ds/OpenSK/settings93.cfg"
#define FE93_TEST_CFG_PATH "sdmc:/3ds/OpenSK/settings93_test.cfg"
#define FE93_MODE_PATH "sdmc:/OpenSK93.mode"

enum {
    FE93_SET_WIDE = 0,
    FE93_SET_INVERT,
    FE93_SET_DIFFICULTY,
    FE93_SET_MASTER,
    FE93_SET_MUSIC,
    FE93_SET_EFFECTS,
    FE93_SET_VOICE,
    FE93_SET_LOOK,
    FE93_SET_FPS,
    FE93_SET_SUBTITLES,
    FE93_SET_FG,
    FE93_SET_COUNT
};
enum { FE93_PAGE_MAIN = 0, FE93_PAGE_SETTINGS, FE93_PAGE_CONTROLS, FE93_PAGE_LOADING };
enum { FE93_ACT_NONE = -1, FE93_ACT_PLAY = 0, FE93_ACT_EXIT = 1, FE93_ACT_CONTINUE = 2 };
enum { FE93_MAIN_COUNT = 5 };

typedef struct Fe93Settings {
    int wide;
    int invert;
    int difficulty; /* 0 novice .. 5 legendary */
    int master, music, effects, voice; /* 0..10 */
    int look_pct, fps, subtitles, fg;
} Fe93Settings;

typedef struct Fe93Input {
    u32 held, down;
    circlePosition pad;
    touchPosition touch;
} Fe93Input;

typedef struct Fe93State {
    Fe93Settings cfg;
    bool interactive;
    bool dirty_top, dirty_bottom;
    bool save_pending;
    bool touch_prev;
    int drag_row;
    int pad_dir;
    int page;
    int sel_main;
    int sel_set;
    int action;
    unsigned frame;
} Fe93State;

static Fe93State fe93;
static const char *fe93_cfg_path = FE93_CFG_PATH;
/* Pixel buffers live on the normal heap only while the frontend is on screen
 * (manual boot or mode F), then are freed before the game initializes. */
static u8 *fe93_top;
static u16 *fe93_bot;
#define FE93_PAIR (FE93_TOP_BYTES + FE93_BOT_BYTES)
static u8 *fe93_title;

static bool fe93_buffers_alloc(void) {
    if (fe93_top && fe93_bot) return true;
    fe93_top = (u8 *)malloc(FE93_TOP_BYTES);
    fe93_bot = (u16 *)malloc(FE93_BOT_BYTES);
    if (!fe93_top || !fe93_bot) {
        free(fe93_top);
        free(fe93_bot);
        fe93_top = NULL;
        fe93_bot = NULL;
        OSK_LOGW("CTR93 frontend buffer alloc failed (%u + %u bytes)",
                 (unsigned)FE93_TOP_BYTES, (unsigned)FE93_BOT_BYTES);
        return false;
    }
    /* Load once before the engine heaps are in use. No SD reads on D-pad input. */
    FILE *f=fopen("sdmc:/3ds/OpenSK/title93.bin","rb");
    if (f) {
        char magic[4];
        size_t bytes=FE93_MAIN_COUNT*FE93_PAIR+FE93_TOP_BYTES;
        if (fread(magic,1,4,f)==4 && !memcmp(magic,"LE93",4)) {
            fe93_title=malloc(bytes);
            if (fe93_title && fread(fe93_title,1,bytes,f)!=bytes) {
                free(fe93_title);
                fe93_title=NULL;
            }
        }
        fclose(f);
    }
    OSK_LOGI("CTR93 Skyrim title assets %d",!!fe93_title);
    return true;
}

static void fe93_buffers_free(void) {
    free(fe93_title);
    fe93_title=NULL;
    free(fe93_top);
    free(fe93_bot);
    fe93_top = NULL;
    fe93_bot = NULL;
}

static const char *const fe93_set_names[FE93_SET_COUNT] = {
    "wide", "invert", "difficulty", "master", "music", "effects", "voice", "look_pct", "fps", "subtitles", "fg"
};
static const int fe93_main_y[FE93_MAIN_COUNT] = {50, 86, 122, 158, 194};
static const int fe93_main_h[FE93_MAIN_COUNT] = {36, 36, 36, 36, 32};

/* ------------------------------------------------------------ settings */

static void fe93_defaults(Fe93Settings *s) {
    s->wide = 0;
    s->invert = 0;
    s->difficulty = 2;
    s->master = 10;
    s->music = 8;
    s->effects = 10;
    s->voice = 10;
    s->look_pct = 150;
    s->fps = 1;
    s->subtitles = 1;
    s->fg = 0;
}

static void fe93_clamp(Fe93Settings *s) {
    s->wide = s->wide ? 1 : 0;
    s->invert = s->invert ? 1 : 0;
    if (s->difficulty < 0) s->difficulty = 0;
    if (s->difficulty > 5) s->difficulty = 5;
    if (s->master < 0) s->master = 0;
    if (s->master > 10) s->master = 10;
    if (s->music < 0) s->music = 0;
    if (s->music > 10) s->music = 10;
    if (s->effects < 0) s->effects = 0;
    if (s->effects > 10) s->effects = 10;
    if (s->voice < 0) s->voice = 0;
    if (s->voice > 10) s->voice = 10;
    if (s->look_pct<25) s->look_pct=25;
    if (s->look_pct>175) s->look_pct=175;
    s->fps=!!s->fps;
    s->subtitles=!!s->subtitles;
    s->fg=!!s->fg;
}

#include <errno.h>
#include "save/save.h"
extern unsigned ctr_trim153(void);
static bool fe93_load_settings(Fe93Settings *s) {
    FILE *f = fopen(fe93_cfg_path, "rb");
    if (!f && errno==ENOENT) {
        char backup[256];
        snprintf(backup,sizeof backup,"%s.bak",fe93_cfg_path);
        f=fopen(backup,"rb");
        if (f) OSK_LOGW("CTR153 recovering settings backup");
    }
    if (!f) return false;
    char line[96];
    int seen = 0;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = 0;
        int v = (int)strtol(eq + 1, NULL, 10);
        if (!strcmp(line, "wide")) { s->wide = v; seen = 1; }
        else if (!strcmp(line, "invert")) { s->invert = v; seen = 1; }
        else if (!strcmp(line, "difficulty")) { s->difficulty = v; seen = 1; }
        else if (!strcmp(line, "master")) { s->master = v; seen = 1; }
        else if (!strcmp(line, "music")) { s->music = v; seen = 1; }
        else if (!strcmp(line, "effects")) { s->effects = v; seen = 1; }
        else if (!strcmp(line, "voice")) { s->voice = v; seen = 1; }
        else if (!strcmp(line, "look_pct")) { s->look_pct = v; seen = 1; }
        else if (!strcmp(line, "fps")) { s->fps = v; seen = 1; }
        else if (!strcmp(line, "subtitles")) { s->subtitles = v; seen = 1; }
        else if (!strcmp(line, "fg")) { s->fg = v; seen = 1; }
    }
    fclose(f);
    fe93_clamp(s);
    return seen != 0;
}

static bool commit153(const char *path,const char *data,unsigned size) {
    char tmp[256],bak[256],readback[256];
    if (size>sizeof readback || strlen(path)+5>sizeof tmp) return false;
    snprintf(tmp,sizeof tmp,"%s.tmp",path);
    snprintf(bak,sizeof bak,"%s.bak",path);
    if (osk_savefs_write(tmp,data,size)!=OSK_OK) return false;
    FILE *f=fopen(tmp,"rb");
    if (!f) return false;
    bool ok=fread(readback,1,size,f)==size && !memcmp(readback,data,size) &&
            fgetc(f)==EOF && !ferror(f);
    if (fclose(f) || !ok) return false;
    struct stat st;
    bool had=stat(path,&st)==0;
    if (!had && errno!=ENOENT) return false;
    if (had && (osk_savefs_remove(bak)!=OSK_OK || rename(path,bak))) return false;
    if (rename(tmp,path)) {
        int err=errno;
        if (had && rename(bak,path)) OSK_LOGE("CTR153 settings rollback errno %d",errno);
        errno=err;
        return false;
    }
    osk_savefs_remove(bak);
    return true;
}
static bool fe93_save_settings(const Fe93Settings *s) {
    char data[256];
    int n = snprintf(data,sizeof data, "version=1\nwide=%d\ninvert=%d\ndifficulty=%d\n"
                       "master=%d\nmusic=%d\neffects=%d\nvoice=%d\nlook_pct=%d\nfps=%d\nsubtitles=%d\nfg=%d\n",
                    s->wide, s->invert, s->difficulty,
                    s->master, s->music, s->effects, s->voice,s->look_pct,s->fps,s->subtitles,s->fg);
    if (n<=0 || (size_t)n>=sizeof data) return false;
    bool ok=commit153(fe93_cfg_path,data,n);
    if (!ok) {
        int err=errno;
        unsigned released=ctr_trim153();
        ok=commit153(fe93_cfg_path,data,n);
        OSK_LOGW("CTR153 cfg errno %d released %u retry %d",err,released,ok?0:errno);
    }
    if (ok)
        OSK_LOGI("CTR93 settings saved wide %d invert %d difficulty %d master %d music %d effects %d voice %d fg %d",
                 s->wide, s->invert, s->difficulty, s->master, s->music, s->effects, s->voice,s->fg);
    else
        OSK_LOGW("CTR93 settings save failed");
    return ok;
}

static void fe93_sync_wide(void) {
    wide93_requested = fe93.cfg.wide != 0;
}

/* ------------------------------------------------------------- colors */

static inline float fe93_clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static inline u32 fe93_mix(u32 a, u32 b, float t) {
    if (t <= 0.f) return a;
    if (t >= 1.f) return b;
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    int br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    int r = ar + (int)((br - ar) * t + (br >= ar ? 0.5f : -0.5f));
    int g = ag + (int)((bg - ag) * t + (bg >= ag ? 0.5f : -0.5f));
    int bl = ab + (int)((bb - ab) * t + (bb >= ab ? 0.5f : -0.5f));
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (bl < 0) bl = 0; else if (bl > 255) bl = 255;
    return ((u32)r << 16) | ((u32)g << 8) | (u32)bl;
}

static inline u32 fe93_scale(u32 c, float k) {
    int r = (int)(((c >> 16) & 255) * k + 0.5f);
    int g = (int)(((c >> 8) & 255) * k + 0.5f);
    int b = (int)((c & 255) * k + 0.5f);
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    return ((u32)r << 16) | ((u32)g << 8) | (u32)b;
}

static inline u8 *fe93_top_at(int x, int y) {
    return fe93_top + ((size_t)x * FE93_TOP_H + (FE93_TOP_H - 1 - y)) * 3;
}

static int fe93_inset(int j, int h, int r) {
    if (r <= 0) return 0;
    if (r > h / 2) r = h / 2;
    if (j < r) {
        int dy = r - j - 1;
        int v = r * r - dy * dy;
        return r - (int)floorf(sqrtf((float)(v > 0 ? v : 0)));
    }
    if (j >= h - r) {
        int dy = j - (h - r);
        int v = r * r - dy * dy;
        return r - (int)floorf(sqrtf((float)(v > 0 ? v : 0)));
    }
    return 0;
}

static inline u16 fe93_565(u32 rgb) {
    unsigned r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    return (u16)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static inline u16 *fe93_bot_at(int x, int y) {
    return fe93_bot + ((size_t)x * FE93_BOT_H + (FE93_BOT_H - 1 - y));
}

static inline void fe93_bot_set(int x, int y, u32 rgb) {
    if ((unsigned)x >= FE93_BOT_W || (unsigned)y >= FE93_BOT_H) return;
    *fe93_bot_at(x, y) = fe93_565(rgb);
}

static inline void fe93_bot_blend(int x, int y, u32 rgb, float a) {
    if ((unsigned)x >= FE93_BOT_W || (unsigned)y >= FE93_BOT_H || a <= 0.f) return;
    u16 *p = fe93_bot_at(x, y);
    if (a >= 1.f) { *p = fe93_565(rgb); return; }
    int ai = (int)(a * 15.f + 0.5f);
    if (ai <= 0) return;
    unsigned dr = (*p >> 11) & 31, dg = (*p >> 5) & 63, db = *p & 31;
    unsigned sr = ((rgb >> 16) & 255) >> 3, sg = ((rgb >> 8) & 255) >> 2, sb = (rgb & 255) >> 3;
    unsigned r = dr + ((int)sr - (int)dr) * ai / 15;
    unsigned g = dg + ((int)sg - (int)dg) * ai / 15;
    unsigned b = db + ((int)sb - (int)db) * ai / 15;
    *p = (u16)((r << 11) | (g << 5) | b);
}

static void fe93_bot_span(int x, int y, int w, u32 rgb) {
    if ((unsigned)y >= FE93_BOT_H) return;
    int x0 = x < 0 ? 0 : x;
    int x1 = x + w > FE93_BOT_W ? FE93_BOT_W : x + w;
    u16 c = fe93_565(rgb);
    for (int i = x0; i < x1; i++) fe93_bot[(size_t)i * FE93_BOT_H + (FE93_BOT_H - 1 - y)] = c;
}

static void fe93_bot_rrect(int x, int y, int w, int h, int r, u32 rgb) {
    for (int j = 0; j < h; j++) {
        int in = fe93_inset(j, h, r);
        fe93_bot_span(x + in, y + j, w - 2 * in, rgb);
    }
}

static void fe93_bot_rrect_grad(int x, int y, int w, int h, int r, u32 ctop, u32 cbot) {
    for (int j = 0; j < h; j++) {
        int in = fe93_inset(j, h, r);
        float t = h > 1 ? (float)j / (h - 1) : 0.f;
        fe93_bot_span(x + in, y + j, w - 2 * in, fe93_mix(ctop, cbot, t));
    }
}

static void fe93_bot_diamond(int cx, int cy, int r, u32 rgb) {
    for (int dy = -r; dy <= r; dy++) {
        int half = r - abs(dy);
        fe93_bot_span(cx - half, cy + dy, half * 2 + 1, rgb);
    }
}

static void fe93_bot_disc(int cx, int cy, int r, u32 rgb) {
    for (int dy = -r; dy <= r; dy++) {
        int v = r * r - dy * dy;
        int half = (int)floorf(sqrtf((float)(v > 0 ? v : 0)));
        fe93_bot_span(cx - half, cy + dy, half * 2 + 1, rgb);
    }
}

static void fe93_bot_triangle(int ax, int ay, int bx, int by, int cx, int cy, u32 rgb) {
    int minx = ax < bx ? (ax < cx ? ax : cx) : (bx < cx ? bx : cx);
    int maxx = ax > bx ? (ax > cx ? ax : cx) : (bx > cx ? bx : cx);
    int miny = ay < by ? (ay < cy ? ay : cy) : (by < cy ? by : cy);
    int maxy = ay > by ? (ay > cy ? ay : cy) : (by > cy ? by : cy);
    if (minx < 0) minx = 0;
    if (miny < 0) miny = 0;
    if (maxx > FE93_BOT_W - 1) maxx = FE93_BOT_W - 1;
    if (maxy > FE93_BOT_H - 1) maxy = FE93_BOT_H - 1;
    float d = (float)((by - cy) * (ax - cx) + (cx - bx) * (ay - cy));
    if (fabsf(d) < 1e-4f) return;
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float a = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / d;
            float b = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / d;
            float c = 1.f - a - b;
            if (a >= -0.01f && b >= -0.01f && c >= -0.01f) fe93_bot_set(x, y, rgb);
        }
    }
}

/* ---------------------------------------------------------------- fonts */

static int fe93_text_width(const char *s, bool large, int scale, int tracking) {
    if (!s) return 0;
    const u8 *adv = large ? title86_adv : g_font_adv;
    int w = 0, n = 0;
    while (*s) {
        int c = glyph83(&s);
        w += adv[c] * scale;
        n++;
    }
    if (n > 1) w += tracking * (n - 1);
    return w;
}

static int fe93_glyph_alpha_raw(const u8 *atlas, int cell, int c, int i, int j) {
    if ((unsigned)i >= (unsigned)cell || (unsigned)j >= (unsigned)cell) return 0;
    int k = ((c >> 4) * cell + j) * cell * 16 + (c & 15) * cell + i;
    return (atlas[k >> 1] >> (k & 1 ? 0 : 4)) & 15;
}

static float fe93_glyph_alpha(const u8 *atlas, int cell, int c, int ox, int oy, int scale) {
    if (scale <= 1) return fe93_glyph_alpha_raw(atlas, cell, c, ox, oy) / 15.f;
    float sx = (ox + 0.5f) / scale - 0.5f;
    float sy = (oy + 0.5f) / scale - 0.5f;
    int x0 = (int)floorf(sx), y0 = (int)floorf(sy);
    float fx = sx - x0, fy = sy - y0;
    int a00 = fe93_glyph_alpha_raw(atlas, cell, c, x0, y0);
    int a10 = fe93_glyph_alpha_raw(atlas, cell, c, x0 + 1, y0);
    int a01 = fe93_glyph_alpha_raw(atlas, cell, c, x0, y0 + 1);
    int a11 = fe93_glyph_alpha_raw(atlas, cell, c, x0 + 1, y0 + 1);
    float a = a00 * (1 - fx) * (1 - fy) + a10 * fx * (1 - fy) +
              a01 * (1 - fx) * fy + a11 * fx * fy;
    return a / 15.f;
}

static void fe93_bot_text(int x, int y, int w, const char *s, bool center, bool large,
                          int scale, u32 ctop, u32 cbot, int tracking, float shadow_a) {
    if (!s || !*s) return;
    const u8 *adv = large ? title86_adv : g_font_adv;
    const u8 *atlas = large ? title86_4bpp : g_font_4bpp;
    int cell = large ? 24 : 16;
    int size = cell * scale;
    int tw = fe93_text_width(s, large, scale, tracking);
    int pen0 = x + (center ? (w - tw) / 2 : 0);
    int off = scale > 1 ? 2 : 1;
    if (shadow_a > 0.f) {
        const char *p = s;
        int pen = pen0;
        while (*p) {
            int c = glyph83(&p);
            for (int oy = 0; oy < size; oy++)
                for (int ox = 0; ox < size; ox++) {
                    float a = fe93_glyph_alpha(atlas, cell, c, ox, oy, scale);
                    if (a > 0.f) fe93_bot_blend(pen + ox + off, y + oy + off, 0x04070c, a * shadow_a);
                }
            pen += adv[c] * scale + tracking;
        }
    }
    const char *p = s;
    int pen = pen0;
    while (*p) {
        int c = glyph83(&p);
        for (int oy = 0; oy < size; oy++) {
            u32 col = fe93_mix(ctop, cbot, size > 1 ? (float)oy / (size - 1) : 0.f);
            for (int ox = 0; ox < size; ox++) {
                float a = fe93_glyph_alpha(atlas, cell, c, ox, oy, scale);
                if (a > 0.f) fe93_bot_blend(pen + ox, y + oy, col, a);
            }
        }
        pen += adv[c] * scale + tracking;
    }
}

static void fe93_draw_top(void) {
    unsigned index=fe93.page==FE93_PAGE_LOADING ? FE93_MAIN_COUNT : fe93.sel_main;
    if (fe93_title) memcpy(fe93_top,fe93_title+index*FE93_PAIR,FE93_TOP_BYTES);
    else memset(fe93_top,0,FE93_TOP_BYTES);
}

/* ----------------------------------------------------- bottom artwork */

static void fe93_bot_bg(void) {
    for (int y = 0; y < FE93_BOT_H; y++) {
        float ty = (float)y / 210.f;
        if (ty > 1.f) ty = 1.f;
        u32 rowc = fe93_mix(0x0a1018u, 0x111d29u, ty);
        for (int x = 0; x < FE93_BOT_W; x++) {
            float ex = ((float)x - 159.5f) / 160.f;
            fe93_bot_set(x, y, fe93_scale(rowc, 1.f - 0.18f * ex * ex));
        }
    }
    /* Corner brackets keep both screens in the same visual frame. */
    for (int i = 0; i < 13; i++) {
        fe93_bot_span(6 + i, 6, 1, 0x4a4030);
        fe93_bot_span(6, 6 + i, 1, 0x4a4030);
        fe93_bot_span(313 - i, 6, 1, 0x4a4030);
        fe93_bot_span(313, 6 + i, 1, 0x4a4030);
    }
}

static void fe93_bot_header(const char *title) {
    fe93_bot_text(0, 8, FE93_BOT_W, title, true, true, 1, 0xf8e8be, 0xcea966, 0, 0.70f);
    fe93_bot_span(18, 36, 122, 0x4a5e70);
    fe93_bot_span(180, 36, 122, 0x4a5e70);
    fe93_bot_span(18, 37, 122, 0x1a2937);
    fe93_bot_span(180, 37, 122, 0x1a2937);
    fe93_bot_diamond(160, 36, 5, 0x8e7a55);
    fe93_bot_diamond(160, 36, 4, 0xdcc18d);
    fe93_bot_diamond(160, 36, 1, 0xfff5d8);
    fe93_bot_diamond(10, 36, 2, 0x9b8559);
    fe93_bot_diamond(310, 36, 2, 0x9b8559);
}

static void fe93_bot_footer_button(int x, int y, int w, int h, const char *label) {
    fe93_bot_rrect(x + 1, y + 2, w, h, 6, 0x05090f);
    fe93_bot_rrect(x, y, w, h, 6, 0x62788b);
    fe93_bot_rrect_grad(x + 1, y + 1, w - 2, h - 2, 5, 0x1b2e3f, 0x111e2a);
    fe93_bot_text(x, y + (h - 16) / 2, w, label, true, false, 1, 0xf2ead9, 0xc3ccd3, 0, 0.55f);
}

static void fe93_bot_footer_line(int y) {
    fe93_bot_span(10, y, 300, 0x3d5061);
    fe93_bot_span(10, y + 1, 300, 0x0b131b);
}

static int fe93_setting_value(int row) {
    switch (row) {
    case FE93_SET_WIDE: return fe93.cfg.wide;
    case FE93_SET_INVERT: return fe93.cfg.invert;
    case FE93_SET_DIFFICULTY: return fe93.cfg.difficulty;
    case FE93_SET_MASTER: return fe93.cfg.master;
    case FE93_SET_MUSIC: return fe93.cfg.music;
    case FE93_SET_EFFECTS: return fe93.cfg.effects;
    case FE93_SET_LOOK: return fe93.cfg.look_pct;
    case FE93_SET_FPS: return fe93.cfg.fps;
    case FE93_SET_SUBTITLES: return fe93.cfg.subtitles;
    case FE93_SET_FG: return fe93.cfg.fg;
    default: return fe93.cfg.voice;
    }
}

static void fe93_setting_set(int row, int value) {
    switch (row) {
    case FE93_SET_WIDE: fe93.cfg.wide = value ? 1 : 0; break;
    case FE93_SET_INVERT: fe93.cfg.invert = value ? 1 : 0; break;
    case FE93_SET_DIFFICULTY: fe93.cfg.difficulty = value; break;
    case FE93_SET_MASTER: fe93.cfg.master = value; break;
    case FE93_SET_MUSIC: fe93.cfg.music = value; break;
    case FE93_SET_EFFECTS: fe93.cfg.effects = value; break;
    case FE93_SET_LOOK: fe93.cfg.look_pct = value; break;
    case FE93_SET_FPS: fe93.cfg.fps = !!value; break;
    case FE93_SET_SUBTITLES: fe93.cfg.subtitles = !!value; break;
    case FE93_SET_FG: fe93.cfg.fg = !!value; break;
    default: fe93.cfg.voice = value; break;
    }
}

static void fe93_setting_changed(int row) {
    fe93_clamp(&fe93.cfg);
    fe93_sync_wide();
    fe93.save_pending = true;
    fe93.dirty_bottom = true;
    OSK_LOGI("CTR93 setting %s %d", fe93_set_names[row], fe93_setting_value(row));
}

static bool fe93_switch(int row) {
    return row==FE93_SET_WIDE || row==FE93_SET_INVERT || row==FE93_SET_FPS ||
           row==FE93_SET_SUBTITLES || row==FE93_SET_FG;
}
static void fe93_setting_toggle(int row) {
    if (fe93_switch(row)) fe93_setting_set(row, !fe93_setting_value(row));
    else if (row==FE93_SET_LOOK) fe93_setting_set(row,fe93.cfg.look_pct>=175?25:fe93.cfg.look_pct+5);
    else if (row == FE93_SET_DIFFICULTY) fe93_setting_set(row, (fe93_setting_value(row) + 1) % 6);
    else {
        int v = fe93_setting_value(row) + 1;
        if (v > 10) v = 0;
        fe93_setting_set(row, v);
    }
    fe93_setting_changed(row);
}

static void fe93_setting_step(int row, int delta) {
    int v = fe93_setting_value(row);
    if (row==FE93_SET_LOOK) {
        fe93_setting_set(row,v+5*delta);
    } else if (fe93_switch(row)) {
        fe93_setting_set(row, delta > 0 ? 1 : 0);
    } else if (row == FE93_SET_DIFFICULTY) {
        v += delta;
        if (v < 0) v = 5;
        if (v > 5) v = 0;
        fe93_setting_set(row, v);
    } else {
        v += delta;
        if (v < 0) v = 0;
        if (v > 10) v = 10;
        fe93_setting_set(row, v);
    }
    fe93_setting_changed(row);
}

static void fe93_reset_settings(void) {
    fe93_defaults(&fe93.cfg);
    fe93_sync_wide();
    fe93.save_pending = true;
    fe93.dirty_bottom = true;
    OSK_LOGI("CTR93 settings reset");
}

static void fe93_bot_page_settings(void) {
    const char *const fe93_set_labels[FE93_SET_COUNT] = {
        L93(wide), L93(invert), L93(difficulty),
        L93(volume), L93(music), L93(effects), L93(voices), L93(look_speed), L93(fps), L93(subtitles),
        "PICA-SR FG (Beta)"
    };
    const char *const fe93_difficulty_names[6] = {
        L93(novice), L93(apprentice), L93(adept), L93(expert), L93(master), L93(legend)
    };
    fe93_bot_header(L93(options));
    for (int i = 0; i < FE93_SET_COUNT; i++) {
        int ry = 38 + i * 15;
        bool sel = i == fe93.sel_set;
        if (sel) {
            fe93_bot_rrect(5, ry, 310, 16, 5, 0x6b8093);
            fe93_bot_rrect(6, ry+1, 308, 14, 4, 0x1b2f41);
            fe93_bot_rrect(9, ry + 2, 2, 12, 1, 0xe6cc91);
        } else {
            fe93_bot_span(20, ry + 14, 280, 0x1a2835);
        }
        u32 lab_top = sel ? 0xf7f3e7 : 0xd4dbe0, lab_bot = sel ? 0xd4dde3 : 0xa9b5be;
        fe93_bot_text(20, ry + 2, 0, fe93_set_labels[i], false, false, 1, lab_top, lab_bot, 0, 0.45f);
        if (fe93_switch(i)) {
            int on = fe93_setting_value(i);
            fe93_bot_rrect(224, ry + 1, 46, 14, 7, on ? 0x927a4c : 0x172633);
            fe93_bot_rrect(225, ry + 2, 44, 12, 6, on ? 0xb08e54 : 0x101c27);
            int kx = on ? 224 + 46 - 8 : 224 + 8;
            fe93_bot_disc(kx, ry + 8, 5, on ? 0xf7e7be : 0x7c8c98);
            fe93_bot_text(274, ry + 2, 38, on ? L93(on) : L93(off), true, false, 1,
                          on ? 0xf5deb0 : 0x8f9ea9, on ? 0xd7b577 : 0x74838d, 0, 0.45f);
        } else if (i == FE93_SET_DIFFICULTY) {
            const char *name = fe93_difficulty_names[fe93.cfg.difficulty];
            int tw = fe93_text_width(name, false, 1, 0);
            fe93_bot_text(246 - tw / 2, ry + 2, 0, name, false, false, 1,
                          sel ? 0xf8e5b7 : 0xe2e7ea, sel ? 0xd7b372 : 0xb1bdc5, 0, 0.45f);
            u32 ac = sel ? 0xf0d9a6 : 0x91a0ac;
            fe93_bot_triangle(194, ry + 11, 202, ry + 5, 202, ry + 17, ac);
            fe93_bot_triangle(298, ry + 11, 290, ry + 5, 290, ry + 17, ac);
        } else {
            int v = fe93_setting_value(i);
            const int tx = 194, tw = 74;
            int cy = ry + 8;
            fe93_bot_rrect(tx, cy - 2, tw, 5, 2, 0x223241);
            int fill = i==FE93_SET_LOOK ? tw*(v-25)/150 : tw*v/10;
            int knob=tx+fill;
            if (fill > 0) {
                if (fill < 4) fill = 4;
                fe93_bot_rrect(tx, cy - 2, fill, 5, 2, sel ? 0xe6cc91 : 0xa98b53);
            }
            fe93_bot_disc(knob, cy, 5, sel ? 0xfff2cf : 0xd6dde1);
            fe93_bot_disc(knob, cy, 3, sel ? 0xd9b678 : 0x8a99a4);
            char buf[24];
            snprintf(buf, sizeof buf, "%d%%", i==FE93_SET_LOOK?v:v*10);
            fe93_bot_text(276, ry + 2, 36, buf, true, false, 1,
                          sel ? 0xf8e5b7 : 0xe2e7ea, sel ? 0xd7b372 : 0xb1bdc5, 0, 0.45f);
        }
    }
    fe93_bot_footer_line(203);
    fe93_bot_footer_button(8, 208, 76, 26, L93(reset));
    fe93_bot_footer_button(236, 208, 76, 26, L93(back));
    if (fe93.sel_set == FE93_SET_WIDE) {
        fe93_bot_text(88, 205, 144, "Upscale to 800x240", true, false, 1, 0x9eacb7, 0x7b8994, 0, 0.0f);
        fe93_bot_text(88, 221, 144, "through PICA-SR", true, false, 1, 0x9eacb7, 0x7b8994, 0, 0.0f);
    } else {
        fe93_bot_text(88, 213, 144, L93(change), true, false, 1, 0x9eacb7, 0x7b8994, 0, 0.0f);
    }
}

static void fe93_controls(bool paused) {
    const char *const fe93_ctl_desc[] = {
        L93(move), L93(look), L93(activate), L93(sprint), L93(jump),
        L93(weapon), L93(left_hand), L93(right_hand), L93(journal), L93(shout),
        L93(favorites), L93(sneak), L93(camera), L93(shout), L93(pause), L93(wait)
    };
    const char *const fe93_ctl_keys[] = {
        L93(stick), L93(cstick), "A", "B", "X", "Y", "L", "R", "ZL", "ZR",
        L93(up), L93(down), L93(left), L93(right), "START", "SELECT"
    };
    fe93_bot_header(paused?L93(paused):L93(pad));
    for (int row = 0; row < 8; row++) {
        int y = 38 + row * 20;
        for (int col = 0; col < 2; col++) {
            int idx = row * 2 + col;
            int colx = col ? 160 : 6;
            int kw = fe93_text_width(fe93_ctl_keys[idx], false, 1, 0) + 12;
            if (kw < 22) kw = 22;
            fe93_bot_rrect(colx, y, kw, 18, 4, 0x687e91);
            fe93_bot_rrect(colx + 1, y + 1, kw - 2, 16, 3, 0x1a2c3b);
            fe93_bot_text(colx, y + 1, kw, fe93_ctl_keys[idx], true, false, 1,
                          0xf5e6bf, 0xd5b67a, 0, 0.45f);
            fe93_bot_text(colx + kw + 4, y + 1, 150-kw, fe93_ctl_desc[idx], false, false, 1,
                          0xe1e7ea, 0xbcc7ce, 0, 0.45f);
        }
    }
    fe93_bot_footer_line(202);
    fe93_bot_text(8, 211, 170, paused?L93(exit_game):L93(hold), false, false, 1, 0xa9b5bd, 0x81909b, 0, 0.3f);
    fe93_bot_footer_button(180, 207, 134, 26, paused?L93(unpause):L93(back));
}

static void fe93_pause_settings(void);
static int fe93_pause_controls(bool quick_load) {
    bool files=true,load=quick_load,accept=quick_load;
    int slot=quick_load?OSK_SAVE_SLOT_QUICK:1;
    bool confirm=false,dirty=true;
    while (aptMainLoop()) {
        if (dirty) {
            u16 *old=fe93_bot;
            fe93_bot=page83;
            fe93_bot_bg();
            if (files) {
                char text[96];
                fe93_bot_header(load?L93(load):L93(save));
                const OskSaveSlotInfo *s=osk_save_io_slot(slot);
                bool valid=s && s->valid;
                if (slot==OSK_SAVE_SLOT_QUICK) snprintf(text,sizeof text,"%s",L93(quick));
                else if (osk_save_slot_is_auto(slot))
                    snprintf(text,sizeof text,L93(auto),slot-OSK_SAVE_SLOT_AUTO_BASE+1);
                else snprintf(text,sizeof text,L93(slot),slot);
                label83(0,37,320,gold83,text,true);
                label83(6,59,308,white83,valid?s->hdr.label:s && s->corrupt?L93(corrupt):L93(empty_slot),true);
                if (valid) {
                    snprintf(text,sizeof text,L93(level_save),(unsigned)osk_save_level(&s->hdr),(unsigned long)s->hdr.save_index);
                    label83(0,78,320,silver83,text,true);
                }
                label83(0,99,320,gold83,!saves93.save_ok?L93(sd):osk_save_io_busy()?L93(busy):
                    accept?(load?L93(load_confirm):L93(overwrite)):
                    load && !valid?L93(no_save):load?L93(a_load):L93(a_save),true);
                label83(0,119,320,silver83,accept?L93(confirm):L93(save_load),true);
                if (!accept) {
                    label83(0,137,320,silver83,L93(quick_hint),true);
                    bool edit=osk_app_chargen_available() && !osk_dialogue_active() && !osk_app_player_dead();
                    rect83(6,158,edit?153:308,34,0x26343e);
                    text86(6,162,edit?153:308,gold83,L93(select_settings),true,true);
                    if (edit) {
                        rect83(161,158,153,34,0x26343e);
                        snprintf(text,sizeof text,"ZR  %s",L93(character));
                        label83(161,167,153,white83,text,true);
                    }
                }
                rule83(199);
                label83(0,212,320,white83,L93(pause_hint),true);
            } else if (!confirm) fe93_controls(true);
            else {
                fe93_bot_header(L93(quit_confirm));
                fe93_bot_text(0,89,320,L93(progress),true,false,1,0xffffff,0xffffff,0,0);
                fe93_bot_text(0,110,320,L93(lost),true,false,1,0xffffff,0xffffff,0,0);
                fe93_bot_footer_button(6,207,134,26,L93(a_quit));
                fe93_bot_footer_button(180,207,134,26,L93(b_cancel));
            }
            fe93_bot=old;
            show83(NULL);
            dirty=false;
        }
        gspWaitForVBlank();
        hidScanInput();
        u32 k=hidKeysDown();
        if (files) {
            if (osk_save_io_busy()) { saves93_handle_io(); dirty=true; }
            if (k&KEY_TOUCH) {
                touchPosition p; hidTouchRead(&p);
                if (p.py>=199) k|=p.px<115?KEY_Y:p.px<210?KEY_X:KEY_B;
                else if (p.py<59) k|=p.px<160?KEY_DLEFT:KEY_DRIGHT;
                else if (!accept && p.py>=155) k|=p.px>=160 && osk_app_chargen_available() &&
                    !osk_dialogue_active() && !osk_app_player_dead()?KEY_ZR:KEY_SELECT;
                else if (p.py>=118) k|=accept?(p.px<160?KEY_A:KEY_B):load?KEY_L:KEY_R;
                else k|=KEY_A;
            }
            if (!k) continue;
            dirty=true;
            if (k&(KEY_START|KEY_B)) {
                if (!accept || quick_load) return 0;
                accept=false;
            } else if ((k&KEY_A) && saves93.save_ok && !osk_save_io_busy()) {
                const OskSaveSlotInfo *s=osk_save_io_slot(slot);
                if (load && (!s || !s->valid)) continue;
                if (accept || (!load && s && !s->valid && !s->corrupt)) return 2+slot*2+load;
                accept=true;
            } else if (!accept) {
                if (k&KEY_SELECT) { fe93_pause_settings(); continue; }
                if ((k&KEY_ZR) && osk_app_chargen_available() && !osk_dialogue_active() &&
                    !osk_app_player_dead() && !saves93_io_busy()) {
                    osk_app_request_race_menu(0);
                    return 0;
                }
                if (k&(KEY_X|KEY_Y)) { files=false; confirm=!!(k&KEY_X); }
                if (k&(KEY_L|KEY_R)) {
                    load=!!(k&KEY_R);
                    slot=load && osk_save_io_latest()>=0?osk_save_io_latest():1;
                }
                int first=load?0:1,last=load?OSK_SAVE_TOTAL_SLOTS-1:OSK_SAVE_MANUAL_SLOTS;
                if (k&KEY_DLEFT) slot=slot==first?last:slot-1;
                if (k&KEY_DRIGHT) slot=slot==last?first:slot+1;
            }
            continue;
        }
        if (k&KEY_TOUCH) {
            touchPosition p;
            hidTouchRead(&p);
            if (p.py>=207 && p.px>=180) k|=KEY_B;
            if (p.py>=207 && p.px<140) k|=confirm?KEY_A:KEY_X;
        }
        if (k&(KEY_START|KEY_B)) {
            if (!confirm) return false;
            confirm=false; dirty=true;
        } else if (confirm && (k&KEY_A)) return true;
        else if (k&KEY_X) confirm=dirty=true;
    }
    return true;
}

static void fe93_bot_page_loading(void) {
    memset(fe93_bot,0,FE93_BOT_BYTES);
    if (!fe93_title)
        fe93_bot_text(0,112,320,L93(loading),true,false,1,0xffffff,0xffffff,0,0);
}

static void fe93_draw_bottom(void) {
    const char *const fe93_main_labels[FE93_MAIN_COUNT] = {
        L93(resume), L93(new_game), L93(settings), L93(controls), L93(quit)
    };
    if (fe93.page == FE93_PAGE_MAIN) {
        if (fe93_title) memcpy(fe93_bot,fe93_title+fe93.sel_main*FE93_PAIR+FE93_TOP_BYTES,FE93_BOT_BYTES);
        else {
            memset(fe93_bot,0,FE93_BOT_BYTES);
            for (int i=0;i<FE93_MAIN_COUNT;i++) {
                u32 color=i==fe93.sel_main ? 0xffffff : 0x999999;
                fe93_bot_text(0,fe93_main_y[i]+10,320,fe93_main_labels[i],true,false,1,color,color,0,0);
            }
        }
        return;
    }
    fe93_bot_bg();
    if (fe93.page == FE93_PAGE_SETTINGS) fe93_bot_page_settings();
    else if (fe93.page == FE93_PAGE_CONTROLS) fe93_controls(false);
    else fe93_bot_page_loading();
}

/* ------------------------------------------------------------- present */

static void fe93_present(void) {
    if (!fe93_top || !fe93_bot) return;
    if (fe93.dirty_top) {
        fe93_draw_top();
        fe93.dirty_top = false;
    }
    if (fe93.dirty_bottom) {
        fe93_draw_bottom();
        fe93.dirty_bottom = false;
    }
    u8 *top = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL);
    u8 *bot = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    if (top) memcpy(top, fe93_top, FE93_TOP_BYTES);
    if (bot) memcpy(bot, fe93_bot, FE93_BOT_BYTES);
    gfxFlushBuffers();
    gfxSwapBuffers();
}

/* --------------------------------------------------------------- input */

static void fe93_activate_main(int i);

static void fe93_open_page(int page) {
    fe93.page = page;
    fe93.dirty_top = true;
    fe93.dirty_bottom = true;
}

#define FE93_PROBE_DIR "sdmc:/3ds/OpenSK/continue93-probe/"
static bool fe93_continue_probe;
static bool fe95_editor_probe;
static bool fe93_has_save(void) {
    /* Before worker init, use the same header/size/backup checks as SCAN. */
    const char *dir=fe93_continue_probe?FE93_PROBE_DIR:SAVES93_DIR;
    for (int i=0;i<OSK_SAVE_TOTAL_SLOTS;i++) {
        char path[320];
        OskSaveHeader header;
        if (i==OSK_SAVE_SLOT_QUICK) snprintf(path,sizeof path,"%squicksave.oss",dir);
        else if (osk_save_slot_is_auto(i))
            snprintf(path,sizeof path,"%sautosave%d.oss",dir,i-OSK_SAVE_SLOT_AUTO_BASE+1);
        else snprintf(path,sizeof path,"%sslot%d.oss",dir,i);
        if (osk_save_read_header(path,&header)==OSK_OK) return true;
    }
    return false;
}

static void fe93_activate_main(int i) {
    if (i == 0) {
        if (!fe93_has_save()) { OSK_LOGI("CTR93 menu continue unavailable"); return; }
        OSK_LOGI("CTR93 menu continue");
        fe93_open_page(FE93_PAGE_LOADING);
        fe93.action = FE93_ACT_CONTINUE;
    } else if (i == 1) {
        OSK_LOGI("CTR93 menu play");
        fe93_open_page(FE93_PAGE_LOADING);
        fe93.action = FE93_ACT_PLAY;
    } else if (i == 2) {
        OSK_LOGI("CTR93 menu settings");
        fe93.sel_set = 0;
        fe93_open_page(FE93_PAGE_SETTINGS);
    } else if (i == 3) {
        OSK_LOGI("CTR93 menu controls");
        fe93_open_page(FE93_PAGE_CONTROLS);
    } else {
        OSK_LOGI("CTR93 menu exit");
        fe93.action = FE93_ACT_EXIT;
    }
}

static void fe93_set_slider_from_x(int row, int x) {
    int max_step=row==FE93_SET_LOOK?30:10;
    int v = ((x - 194) * max_step + 37) / 74;
    if (v < 0) v = 0;
    if (v > max_step) v = max_step;
    if (row==FE93_SET_LOOK) v=25+5*v;
    if (v != fe93_setting_value(row)) {
        fe93_setting_set(row, v);
        fe93_setting_changed(row);
    }
}

static void fe93_step_main(u32 down, bool touch_press, int tx, int ty) {
    if (down & (KEY_DUP|KEY_DDOWN)) fe93.dirty_top=true;
    if (down & KEY_DUP) {
        fe93.sel_main = (fe93.sel_main + FE93_MAIN_COUNT - 1) % FE93_MAIN_COUNT;
        fe93.dirty_bottom = true;
    }
    if (down & KEY_DDOWN) {
        fe93.sel_main = (fe93.sel_main + 1) % FE93_MAIN_COUNT;
        fe93.dirty_bottom = true;
    }
    if (down & (KEY_A | KEY_START)) {
        fe93_activate_main(fe93.sel_main);
        return;
    }
    if (touch_press) {
        for (int i = 0; i < FE93_MAIN_COUNT; i++) {
            int y = fe93_main_y[i], h = fe93_main_h[i];
            if (tx >= 16 && tx < 304 && ty >= y && ty < y + h) {
                fe93.sel_main = i;
                fe93_activate_main(i);
                return;
            }
        }
    }
}

static void fe93_step_settings(u32 down, bool touch_press, bool touch_held, int tx, int ty) {
    if (down & KEY_DUP) {
        fe93.sel_set = (fe93.sel_set + FE93_SET_COUNT - 1) % FE93_SET_COUNT;
        fe93.dirty_bottom = true;
    }
    if (down & KEY_DDOWN) {
        fe93.sel_set = (fe93.sel_set + 1) % FE93_SET_COUNT;
        fe93.dirty_bottom = true;
    }
    if (down & (KEY_B | KEY_START)) {
        OSK_LOGI("CTR93 menu settings back");
        fe93.sel_main = 2;
        fe93_open_page(FE93_PAGE_MAIN);
        return;
    }
    if (down & KEY_X) {
        fe93_reset_settings();
    }
    if (down & KEY_DLEFT) fe93_setting_step(fe93.sel_set, -1);
    if (down & KEY_DRIGHT) fe93_setting_step(fe93.sel_set, 1);
    if (down & KEY_A) fe93_setting_toggle(fe93.sel_set);

    if (touch_press) {
        if (ty >= 204) {
            fe93.drag_row = -1;
            if (tx < 88) {
                fe93_reset_settings();
            } else if (tx > 232) {
                OSK_LOGI("CTR93 menu settings back");
                fe93.sel_main = 2;
                fe93_open_page(FE93_PAGE_MAIN);
            }
            return;
        }
        if (ty >= 38 && ty < 38 + FE93_SET_COUNT * 15 && tx >= 6 && tx < 314) {
            int row = (ty - 38) / 15;
            fe93.sel_set = row;
            fe93.dirty_bottom = true;
            if (fe93_switch(row)) {
                fe93_setting_set(row, !fe93_setting_value(row));
                fe93_setting_changed(row);
            } else if (row == FE93_SET_DIFFICULTY) {
                fe93_setting_step(row, tx < 253 ? -1 : 1);
            } else {
                if (tx >= 184) {
                    fe93.drag_row = row;
                    fe93_set_slider_from_x(row, tx);
                }
            }
        }
    } else if (touch_held && fe93.drag_row >= FE93_SET_MASTER) {
        fe93_set_slider_from_x(fe93.drag_row, tx);
    }
}

static void fe93_step_controls(bool leave) {
    if (leave) {
        OSK_LOGI("CTR93 menu controls back");
        fe93.sel_main = 2;
        fe93_open_page(FE93_PAGE_MAIN);
    }
}

static bool fe93_paused_settings;
static void fe93_step(const Fe93Input *in) {
    u32 held = in ? in->held : 0;
    u32 down = in ? in->down : 0;
    bool touch_held = (held & KEY_TOUCH) != 0;
    bool touch_press = touch_held && (!fe93.touch_prev || (down & KEY_TOUCH));
    int tx = touch_held ? (int)in->touch.px : 0;
    int ty = touch_held ? (int)in->touch.py : 0;

    int dir = 0;
    if (in) {
        if (in->pad.dy > 70) dir = 1;
        else if (in->pad.dy < -70) dir = 2;
        else if (in->pad.dx > 70) dir = 3;
        else if (in->pad.dx < -70) dir = 4;
    }
    if (dir && dir != fe93.pad_dir) {
        if (dir == 1) down |= KEY_DUP;
        else if (dir == 2) down |= KEY_DDOWN;
        else if (dir == 3) down |= KEY_DRIGHT;
        else down |= KEY_DLEFT;
    }
    fe93.pad_dir = dir;

    if (fe93.page == FE93_PAGE_MAIN) {
        fe93_step_main(down, touch_press, tx, ty);
    } else if (fe93.page == FE93_PAGE_SETTINGS) {
        fe93_step_settings(down, touch_press, touch_held, tx, ty);
    } else if (fe93.page == FE93_PAGE_CONTROLS) {
        if ((down & (KEY_B | KEY_A | KEY_START)) || touch_press) fe93_step_controls(true);
    }
    if (!touch_held) fe93.drag_row = -1;
    fe93.touch_prev = touch_held;
    if (fe93_paused_settings) return;
    if (fe93.save_pending && fe93.drag_row < 0) {
        fe93_save_settings(&fe93.cfg);
        fe93.save_pending = false;
    }
    if (fe93.dirty_top || fe93.dirty_bottom || !fe93.frame) fe93_present();
    fe93.frame++;
}

/* ---------------------------------------------------------------- run */

static void (*fe93_script_hook)(unsigned frame, Fe93Input *in);

static int fe93_mode_file(void) {
    FILE *f = fopen(FE93_MODE_PATH, "r");
    if (!f) return -1;
    int c = fgetc(f);
    fclose(f);
    return c;
}

static bool fe93_automated_run(void) {
    const char *show = getenv("OSK_FRONTEND93_SHOW");
    if (show && *show && strcmp(show, "0")) return false;
    const char *skip = getenv("OSK_FRONTEND93_SKIP");
    if (skip && *skip && strcmp(skip, "0")) return true;
    if (getenv("CTR_BENCH")) return true;
    int c = fe93_mode_file();
    if (c=='I') return true; /* dungeon streaming probe */
    /* Existing automated modes (logic 'T', replay 'R', early 'E', baseline 'B')
     * stay headless. Any other value (e.g. 'M') keeps the menu up so a replay
     * can drive it; simulate() then takes the normal play path. */
    return c == 'T' || c == 'R' || c == 'E' || c == 'B' || c == 'X' || c == 'D' || c=='H' || c=='J' || c=='j' || c=='N' || c=='K' || c=='S' || c=='s' || c=='Z' || c=='W' || c=='w' || c=='U' || c=='u' || c=='g' || c=='d';
}

static int fe93_run(void) {
    fe93.frame = 0;
    fe93.action = FE93_ACT_NONE;
    fe93.page = FE93_PAGE_MAIN;
    fe93.sel_main = fe93_has_save() ? 0 : 1;
    fe93.sel_set = 0;
    fe93.pad_dir = 0;
    fe93.touch_prev = false;
    fe93.save_pending = false;
    fe93.drag_row = -1;
    fe93.dirty_top = true;
    fe93.dirty_bottom = true;
    while (aptMainLoop()) {
        Fe93Input in;
        memset(&in, 0, sizeof in);
        if (fe93_script_hook) {
            fe93_script_hook(fe93.frame, &in);
        } else {
            hidScanInput();
            in.held = hidKeysHeld();
            in.down = hidKeysDown();
            if (in.held & KEY_TOUCH) hidTouchRead(&in.touch);
            hidCircleRead(&in.pad);
        }
        fe93_step(&in);
        gspWaitForVBlank();
        if (fe93.action >= 0) break;
    }
    if (fe93.action < 0) fe93.action = FE93_ACT_EXIT;
    return fe93.action;
}

static void fe93_apply_runtime(void) {
    fps93_enabled=fe93.cfg.fps;
    OSK_LOGI("CTR93 C-stick %d percent FPS overlay %d",fe93.cfg.look_pct,fe93.cfg.fps);
    OskUiSettings *st = osk_ui_settings();
    if (st) {
        st->invert_y = fe93.cfg.invert;
        st->subtitles_general = fe93.cfg.subtitles;
        /* Invert OpenSK's speed = 0.25 + 1.5 * look. Keep the stick dead zone. */
        st->look=(fe93.cfg.look_pct-25)/150.f;
        st->difficulty = fe93.cfg.difficulty;
        st->master_volume = (f32)fe93.cfg.master / 10.f;
        st->music_volume = (f32)fe93.cfg.music / 10.f;
        st->effects_volume = (f32)fe93.cfg.effects / 10.f;
        st->voice_volume = (f32)fe93.cfg.voice / 10.f;
        OskAppOptions o = {
            .timescale = st->timescale,
            .invert_y = st->invert_y,
            .music_volume = st->music_volume,
            .effects_volume = st->effects_volume,
            .voice_volume = st->voice_volume,
            .master_volume = st->master_volume,
            .look = st->look,
            .hud_opacity = st->hud_opacity,
            .difficulty = st->difficulty,
            .crosshair = st->crosshair,
            .floating_markers = st->floating_markers,
            .hud_scale = st->hud_scale,
            .subtitle_scale = st->subtitle_scale,
            .autosave_rest = st->autosave_rest,
            .autosave_wait = st->autosave_wait,
            .autosave_travel = st->autosave_travel,
            .autosave_character = st->autosave_character,
            .autosave_minutes = st->autosave_minutes,
            .fade_actor = st->fade_actor,
            .fade_item = st->fade_item,
            .fade_object = st->fade_object,
            .fov = st->fov
        };
        osk_app_apply_options(&o);
    }
    fe93_sync_wide();
    OSK_LOGI("CTR93 applied wide %d invert %d difficulty %d master %d music %d effects %d voice %d",
             fe93.cfg.wide, fe93.cfg.invert, fe93.cfg.difficulty,
             fe93.cfg.master, fe93.cfg.music, fe93.cfg.effects, fe93.cfg.voice);
    osk_log_flush();
}

/* ------------------------------------------------ mode F frontend test */

static int fe93_file_snapshot(const char *path, u8 *buf, size_t cap, size_t *len) {
    *len = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, cap, f);
    int extra = fgetc(f);
    bool bad = ferror(f) != 0 || extra != EOF;
    fclose(f);
    *len = n;
    return bad ? -1 : 1;
}

static bool fe93_settings_equal(const Fe93Settings *a, const Fe93Settings *b) {
    return a->wide == b->wide && a->fg == b->fg && a->invert == b->invert &&
           a->look_pct == b->look_pct && a->fps == b->fps && a->subtitles == b->subtitles &&
           a->difficulty == b->difficulty && a->master == b->master &&
           a->music == b->music && a->effects == b->effects && a->voice == b->voice;
}

static Fe93Input fe93_touch_f(int x, int y, bool press) {
    Fe93Input in;
    memset(&in, 0, sizeof in);
    if (press) {
        in.held = KEY_TOUCH;
        in.down = KEY_TOUCH;
        in.touch.px = (u16)x;
        in.touch.py = (u16)y;
    }
    return in;
}

static bool fe93_capture_page(const char *name) {
    if (!fe93_top || !fe93_bot) return false;
    char path[64];
    int n = snprintf(path, sizeof path, "sdmc:/front93_%s.bgr", name);
    if (n <= 0 || (size_t)n >= sizeof path) return false;
    FILE *f = fopen(path, "wb");
    if (!f) {
        OSK_LOGW("CTR93 F capture open failed: %s", path);
        return false;
    }
    u8 row[FE93_TOP_W * 3];
    bool ok = true;
    for (int y = 0; y < FE93_TOP_H && ok; y++) {
        for (int x = 0; x < FE93_TOP_W; x++) {
            const u8 *p = fe93_top_at(x, y);
            row[x * 3] = p[0];
            row[x * 3 + 1] = p[1];
            row[x * 3 + 2] = p[2];
        }
        if (fwrite(row, 1, sizeof row, f) != sizeof row) ok = false;
    }
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        OSK_LOGW("CTR93 F capture top write failed: %s", name);
        return false;
    }

    n = snprintf(path, sizeof path, "sdmc:/front93_%s.raw", name);
    if (n <= 0 || (size_t)n >= sizeof path) return false;
    f = fopen(path, "wb");
    if (!f) {
        OSK_LOGW("CTR93 F capture open failed: %s", path);
        return false;
    }
    ok = fwrite(fe93_bot, 1, FE93_BOT_BYTES, f) == FE93_BOT_BYTES;
    if (fclose(f) != 0) ok = false;
    if (!ok) {
        OSK_LOGW("CTR93 F capture bottom write failed: %s", name);
        return false;
    }
    OSK_LOGI("CTR93 F capture %s top %u bottom %u", name,
             (unsigned)FE93_TOP_BYTES, (unsigned)FE93_BOT_BYTES);
    return true;
}

static bool fe93_f_selftest(void) {
    static u8 before[1024], after[1024];
    size_t before_len = 0, after_len = 0;
    int before_state, after_state;
    const char *reason = "ok";
    bool ok = true, loaded = false, same = false;
    Fe93Input in;
    Fe93Settings reload;

    /* Redirect every settings operation to the isolated test file. The real
     * settings93.cfg is only read below in the preservation snapshot. */
    fe93_cfg_path = FE93_TEST_CFG_PATH;
    memset(&fe93, 0, sizeof fe93);
    fe93_defaults(&fe93.cfg);
    fe93_clamp(&fe93.cfg);
    fe93_sync_wide();
    fe93.interactive = false;
    fe93.page = FE93_PAGE_MAIN;
    fe93.sel_main = 0;
    fe93.sel_set = 0;
    fe93.pad_dir = 0;
    fe93.touch_prev = false;
    fe93.drag_row = -1;
    fe93.save_pending = false;
    fe93.action = FE93_ACT_NONE;
    fe93.frame = 0;
    fe93.dirty_top = true;
    fe93.dirty_bottom = true;

    before_state = fe93_file_snapshot(FE93_CFG_PATH, before, sizeof before, &before_len);
    OSK_LOGI("CTR93 F isolated config %s existing %d", FE93_TEST_CFG_PATH, before_state);
    if (!fe93_save_settings(&fe93.cfg)) { ok = false; reason = "isolated config write"; goto done; }

    /* Main page, first presented frame. */
    memset(&in, 0, sizeof in);
    fe93_step(&in);
    gspWaitForVBlank();
    if (fe93.page != FE93_PAGE_MAIN) { ok = false; reason = "main page"; goto done; }
    if (!fe93_capture_page("main")) { ok = false; reason = "main capture"; goto done; }
    OSK_LOGI("CTR93 F page main");
    /* Exercise the movie's scrolling list independently of touch activation. */
    in.down=KEY_DUP; fe93_step(&in); gspWaitForVBlank();
    if (fe93.sel_main!=4 || !fe93_capture_page("quit")) { ok=false; reason="wrap up"; goto done; }
    in.down=KEY_DDOWN; fe93_step(&in); gspWaitForVBlank();
    if (fe93.sel_main!=0) { ok=false; reason="wrap down"; goto done; }

    /* Touch "Настройки" on the bottom menu. */
    in = fe93_touch_f(160, 140, true); fe93_step(&in); gspWaitForVBlank();
    if (fe93.page != FE93_PAGE_SETTINGS) { ok = false; reason = "settings open"; goto done; }
    in = fe93_touch_f(0, 0, false); fe93_step(&in); gspWaitForVBlank();

    /* New profiles default to wide OFF. Capture the selected row and its hint. */
    if (fe93.cfg.wide != 0 || wide93_requested) { ok = false; reason = "wide default"; goto done; }
    OSK_LOGI("CTR93 F wide default %d hint %d", fe93.cfg.wide, fe93.sel_set == FE93_SET_WIDE);
    if (!fe93_capture_page("settings")) { ok = false; reason = "settings capture"; goto done; }
    /* Touch row 0 "Широкий экран" -> on, then off again. */
    in = fe93_touch_f(100, 52, true); fe93_step(&in); gspWaitForVBlank();
    in = fe93_touch_f(0, 0, false); fe93_step(&in); gspWaitForVBlank();
    if (fe93.cfg.wide != 1 || !wide93_requested) { ok = false; reason = "wide touch on"; goto done; }
    in = fe93_touch_f(100, 52, true); fe93_step(&in); gspWaitForVBlank();
    in = fe93_touch_f(0, 0, false); fe93_step(&in); gspWaitForVBlank();
    if (fe93.cfg.wide != 0 || wide93_requested) { ok = false; reason = "wide touch off"; goto done; }

    /* Touch the Music slider at 50% (row 4, x 231 on the 194..268 track). */
    in = fe93_touch_f(231, 110, true); fe93_step(&in); gspWaitForVBlank();
    in = fe93_touch_f(0, 0, false); fe93_step(&in); gspWaitForVBlank();
    if (fe93.cfg.music != 5) { ok = false; reason = "music touch"; goto done; }
    if (fe93.cfg.look_pct!=150 || !fe93.cfg.fps) { ok=false; reason="input defaults"; goto done; }
    in=fe93_touch_f(231,150,true); fe93_step(&in);
    in=fe93_touch_f(0,0,false); fe93_step(&in);
    in=fe93_touch_f(245,165,true); fe93_step(&in);
    in=fe93_touch_f(0,0,false); fe93_step(&in);
    if (!fe93.cfg.subtitles) { ok=false; reason="general subtitles default"; goto done; }
    in=fe93_touch_f(245,180,true); fe93_step(&in);
    in=fe93_touch_f(0,0,false); fe93_step(&in);
    if (fe93.cfg.subtitles) { ok=false; reason="general subtitles switch"; goto done; }
    if (fe93.cfg.fg) { ok=false; reason="FG default"; goto done; }
    in=fe93_touch_f(245,195,true); fe93_step(&in);
    in=fe93_touch_f(0,0,false); fe93_step(&in);
    if (!fe93.cfg.fg) { ok=false; reason="FG switch"; goto done; }
    if (fe93.cfg.look_pct!=100 || fe93.cfg.fps) { ok=false; reason="input settings"; goto done; }
    OSK_LOGI("CTR93 F page settings wide %d music %d", fe93.cfg.wide, fe93.cfg.music);

    /* Reload the isolated file from disk and compare every saved field. */
    fe93_defaults(&reload);
    loaded = fe93_load_settings(&reload);
    same = loaded && fe93_settings_equal(&reload, &fe93.cfg);
    OSK_LOGI("CTR93 F persistence loaded %d match %d wide %d music %d",
             loaded ? 1 : 0, same ? 1 : 0, reload.wide, reload.music);
    if (!loaded || !same || reload.wide != 0 || reload.music != 5) {
        ok = false; reason = "persistence"; goto done;
    }

    /* Touch the footer Back button. */
    in = fe93_touch_f(260, 220, true); fe93_step(&in); gspWaitForVBlank();
    if (fe93.page != FE93_PAGE_MAIN) { ok = false; reason = "settings back"; goto done; }
    in = fe93_touch_f(0, 0, false); fe93_step(&in); gspWaitForVBlank();

    /* Touch "Управление". */
    in = fe93_touch_f(160, 176, true); fe93_step(&in); gspWaitForVBlank();
    if (fe93.page != FE93_PAGE_CONTROLS) { ok = false; reason = "controls open"; goto done; }
    in = fe93_touch_f(0, 0, false); fe93_step(&in); gspWaitForVBlank();
    if (!fe93_capture_page("controls")) { ok = false; reason = "controls capture"; goto done; }
    {
        circlePosition zero={0},turn={.dx=120};
        OskInput game=pad56(KEY_ZR|KEY_DDOWN,KEY_ZR|KEY_DDOWN,zero,turn);
        OskInput menu=pad56(KEY_A|KEY_X,KEY_A|KEY_X,zero,zero);
        if (game.buttons!=(OSK_BTN_EXT_R2|OSK_BTN_DOWN) || game.pressed!=game.buttons ||
            game.rx<.5f || game.ry!=0.f || menu.pressed!=(OSK_BTN_CROSS|OSK_BTN_TRIANGLE)) {
            ok=false; reason="New 3DS bindings"; goto done;
        }
        OSK_LOGI("CTR93 input ZR shout Down sneak A accept X favorite C-stick %.2f",game.rx);
    }
    OSK_LOGI("CTR93 F page controls");

    /* Touch anywhere on the controls page to return to the main menu. */
    in = fe93_touch_f(160, 120, true); fe93_step(&in); gspWaitForVBlank();
    if (fe93.page != FE93_PAGE_MAIN) { ok = false; reason = "controls back"; goto done; }
    in = fe93_touch_f(0, 0, false); fe93_step(&in); gspWaitForVBlank();

    /* Touch "Выход": clean exit before any game initialization. */
    in = fe93_touch_f(160, 210, true); fe93_step(&in); gspWaitForVBlank();
    if (fe93.action != FE93_ACT_EXIT) { ok = false; reason = "exit action"; goto done; }
    OSK_LOGI("CTR93 F exit action %d page %d", fe93.action, fe93.page);

done:
    fe93_cfg_path = FE93_CFG_PATH;
    after_state = fe93_file_snapshot(FE93_CFG_PATH, after, sizeof after, &after_len);
    bool preserved = before_state >= 0 && before_state == after_state &&
        (before_state == 0 || (before_state == 1 && before_len == after_len &&
                               memcmp(before, after, before_len) == 0));
    OSK_LOGI("CTR93 F existing config preserved %d", preserved ? 1 : 0);
    if (ok && !preserved) { ok = false; reason = "existing config modified"; }
    OSK_LOGI("CTR93 F test %s%s%s", ok ? "PASS" : "FAIL",
             ok ? "" : " reason=", ok ? "" : reason);
    osk_log_flush();
    return ok;
}

static bool fe93_boot(void) {
    language93_load("sdmc:/3ds/OpenSK/language93.txt");
    extern int ctr_russian_labels;
    ctr_russian_labels=language93==0;
    OSK_LOGI("CTR93 native language %s",languages93[language93]);
    int mode = fe93_mode_file();
    if (mode=='G') gpu_probe107=true;
    if (mode=='Q') gpu_probe107=probe109=shots109=true;
    if (gpu_probe107) {
        mode='H';
        fe93_cfg_path="sdmc:/3ds/OpenSK/settings_intro95.cfg";
    }
    if (mode == 'F') {
        fe93.interactive = false;
        OSK_LOGI("CTR93 F test start");
        osk_log_flush();
        bool ok = false;
        if (!fe93_buffers_alloc()) {
            OSK_LOGI("CTR93 F fail buffer alloc");
        } else {
            ok = fe93_f_selftest();
            fe93_buffers_free();
        }
        OSK_LOGI("CTR93 frontend %s", ok ? "PASS" : "FAIL");
        osk_log_flush();
        return false;
    }
    fe93_defaults(&fe93.cfg);
    if (mode=='C' || mode=='P') {
        fe95_editor_probe=mode=='P';
        fe93_continue_probe=true;
        fe93_activate_main(0);
        return fe93.action==FE93_ACT_CONTINUE;
    }
    bool loaded = fe93_load_settings(&fe93.cfg);
    fe93_clamp(&fe93.cfg);
    fe93_sync_wide();
    if (mode=='H') {
        /* Drive the same New Game action as the touchscreen. */
        fe93.interactive=true;
        fe93_activate_main(1);
        return fe93.action==FE93_ACT_PLAY;
    }
    OSK_LOGI("CTR93 settings %s wide %d invert %d difficulty %d master %d music %d effects %d voice %d",
             loaded ? "loaded" : "defaults", fe93.cfg.wide, fe93.cfg.invert, fe93.cfg.difficulty,
             fe93.cfg.master, fe93.cfg.music, fe93.cfg.effects, fe93.cfg.voice);
    osk_log_flush();
    if (fe93_automated_run()) {
        fe93.interactive = false;
        OSK_LOGI("CTR93 menu skipped automated");
        osk_log_flush();
        return true;
    }
    if (!fe93_buffers_alloc()) {
        fe93.interactive = false;
        OSK_LOGI("CTR93 menu skipped: buffer alloc failed");
        osk_log_flush();
        return true;
    }
    fe93.interactive = true;
    int action = fe93_run();
    fe93_buffers_free();
    if (action == FE93_ACT_EXIT) {
        fe93.interactive = false;
        OSK_LOGI("CTR93 exit");
        osk_log_flush();
        return false;
    }
    OSK_LOGI("CTR93 play");
    osk_log_flush();
    return true;
}

static void fe93_pause_settings(void) {
    Fe93Settings before=fe93.cfg;
    int old_page=fe93.page,old_main=fe93.sel_main;
    unsigned tick=0;
    fe93_paused_settings=true;
    fe93.sel_set=fe93.pad_dir=0;
    fe93.drag_row=-1;
    fe93.touch_prev=true;
    fe93_open_page(FE93_PAGE_SETTINGS);
    while (fe93.page==FE93_PAGE_SETTINGS && aptMainLoop()) {
        if (fe93.dirty_bottom) {
            u16 *old=fe93_bot;
            fe93_bot=page83;
            fe93_bot_bg();
            fe93_bot_page_settings();
            fe93_bot=old;
            show83(NULL);
            fe93.dirty_bottom=false;
        }
        gspWaitForVBlank();
        Fe93Input in={0};
        if (fe93_script_hook) fe93_script_hook(tick++,&in);
        else {
            hidScanInput();
            in.held=hidKeysHeld();
            in.down=hidKeysDown();
            hidCircleRead(&in.pad);
            if (in.held&KEY_TOUCH) hidTouchRead(&in.touch);
        }
        fe93_step(&in);
    }
    fe93_paused_settings=false;
    fe93.page=old_page;
    fe93.sel_main=old_main;
    if (fe93.save_pending) {
        /* FG is a CTR-only preference. No engine settings image changed. */
        before.fg=fe93.cfg.fg;
        if (!memcmp(&before,&fe93.cfg,sizeof before)) {
            if (ctr93_persist_cfg && !fe93_save_settings(&fe93.cfg)) osk_app_message(L93(sd));
        } else {
            fe93_apply_runtime();
            ctr93_sync_settings();
        }
        fe93.save_pending=false;
    }
}

static bool fe93_was_interactive(void) {
    return fe93.interactive;
}

static int fe93_action(void) {
    return fe93.action;
}

#endif
