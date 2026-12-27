/* CTR93 real save/load and system request glue.
 *
 * This is the CTR counterpart of main_vita.c's "session" section (S, map_extra,
 * start_load, apply_image, handle_io, handle_event and the console/system
 * request path).  It only uses the original engine APIs that are linked into
 * shared.o by engine/gfx/ctr/check_shared.sh:
 *
 *   engine/save/save.c, save_io.c   osk_save_io_*, osk_save_*, reload/autosave
 *   engine/app/app_saves.c          osk_app_saves_*
 *   engine/app/app.c                osk_app_save_state/load_state, new_game,
 *                                   pause, system requests, console callbacks
 *   engine/ui                       osk_ui_* menus, settings, map chunk
 *   engine/dialogue + chargen       OskUiContext fields
 *
 * State lives in static process-lifetime storage, and every function is static,
 * so this header has no link-time footprint of its own.  Saves go to
 * sdmc:/3ds/OpenSK/saves/ in the engine's OSKV format (slot1.oss ..
 * slot64.oss, quicksave.oss, autosave1..3.oss), written by the engine's save
 * worker thread and applied on the game thread after the read completes.
 *
 * Integration points (play.h / movie84.h / main.c), in order:
 *
 * 1. Include this header after "movie84.h" (or at least after app/ui headers)
 *    and call saves93_init(NULL) once after setup84() / osk_ui_init():
 *
 *        setup84();                 // osk_ui_init + SWF host + map tables
 *        saves93_init(NULL);        // save worker, settings.oss, snapshot, scan
 *        saves93_set_played(1);     // play56 is already in the world (not from title)
 *        fe93_apply_runtime();      // optional native frontend values win later
 *
 *    osk_ui_init() must already have run: saves93_init() loads settings.oss
 *    over the UI defaults.  Call it before fe93_apply_runtime() so the CTR
 *    frontend's settings93.cfg fields keep priority on the shared settings
 *    struct.  If the frontend owns all settings, define
 *    SAVES93_PERSIST_SETTINGS 0 before including this header.
 *
 * 2. Once per main-loop frame (also during menus, loading and pauses) call:
 *
 *        saves93_frame(ctx, scene, real_dt, off);
 *
 *    ctx is the OskUiContext used for the menus (saves93_ui_context() builds
 *    the full one from a scene frame), scene may be NULL while the app has no
 *    frame yet, real_dt is wall seconds for this frame (not the fixed 1/30),
 *    and off is 1 when saving must not happen (title/capture/scripted run).
 *    saves93_frame() polls the save worker (applies a finished read), consumes
 *    any pending system request (including quit), drives osk_app_saves_frame
 *    (autosave/quick-save timers) and flushes changed settings.  It copies
 *    ctx internally, so the caller's context need only be valid for the call;
 *    call saves93_set_played(1) once the game is live so autosaves and
 *    New Game know a game exists.
 *
 *    To build the context before the menu update:
 *        OskUiContext ctx;
 *        saves93_ui_context(&ctx, scene); // then set map_shown/local for a map screen
 *    or keep the existing ctx builder in movie84.h and fill the same fields.
 *    saves93_frame() may run before or after the menu update as long as it
 *    runs every frame.
 *
 * 3. After every osk_ui_update() result call
 *
 *        OskUiEvent ev = osk_ui_update(&in, &ctx, dt);
 *        saves93_event(ev, &ctx);
 *
 *    This handles RESUME, SAVE, LOAD, CONTINUE, NEW_GAME, QUIT_TITLE, EXIT,
 *    OPTIONS_CHANGED, FAST_TRAVEL, WAIT_BEGIN, WAIT_HOUR, MAGIC and RACE_MENU
 *    exactly as main_vita.c's handle_event().  Open the engine's own title,
 *    pause (Save Game / Load Game) or journal System page as usual
 *    (osk_ui_open(OSK_UI_TITLE/PAUSE/LOAD/SAVE) and osk_ui_update); its
 *    SAVE/LOAD/CONTINUE/EXIT events become real file operations here.
 *    Remove the inline FAST_TRAVEL / WAIT_HOUR handling in movie84.h when
 *    routing events here so they are not applied twice.  For the built-in
 *    fallbacks also call osk_ui_tick_status(dt) once per frame and
 *    osk_ui_box_enable(1) when the player may answer boxes
 *    (saves93_load_failed() falls back to osk_app_message() when boxes are off).
 *
 * 4. Quit / console / quick keys:
 *    - Check saves93_quit_requested() in the loop and in main.c after the
 *      loop/iteration: it becomes 1 on OSK_UI_ACT_EXIT (title menu Exit) and
 *      on OSK_APP_SYS_QUIT (console qqq / script Game.Quit).  Break the loop,
 *      call saves93_shutdown() and return from main(); libctru's aptMainLoop /
 *      process teardown performs the actual exit, so no hardware register is
 *      touched here.  For an immediate platform exit set a hook with
 *      saves93_set_quit_hook(fn, user); otherwise the flag is enough.
 *    - Call saves93_console_frame(&in, dt) before play_tick()/menu input.
 *      It toggles the original dev console with L+R+SELECT (pausing the app),
 *      feeds it while open, swallows the pad, and unpauses when it closes.
 *      Draw it in land_draw with osk_console_draw() when
 *      osk_console_is_open().  System requests are taken every frame by
 *      saves93_frame() (OSK_APP_SYS_LOAD closes the console, unpauses and
 *      queues the read; OSK_APP_SYS_QUIT requests quit).
 *    - Optional in-game shortcuts helper saves93_shortcuts(&in, &ctx):
 *      SELECT+START toggles the debug HUD, L+START quick-saves, R+START
 *      quick-loads.  Call it only when no menu/dialogue/magic menu owns the
 *      pad; it clears the START bits it consumes.
 *    - Optional death reload helper saves93_death_tick(input_owned) mirrors
 *      main_vita.c's death_frame(): after the death camera it loads the
 *      newest save, then older ones, and opens OSK_UI_TITLE when none is left.
 *
 * 5. If a custom CTR menu (movie84.h / tab83 / current84) is open while a load
 *    completes, saves93_event()/saves93_frame() already close the engine UI
 *    and unpause; install a loaded hook with
 *        saves93_set_loaded_hook(fn, user);
 *    to also drop the CTR-side menu state (set tab83 = 0 / release stream84 /
 *    reset layout) before the next play_tick().  The hook runs on the game
 *    thread after osk_app_load_state() and osk_ui_map_read_chunk() succeeded.
 *
 * Manual save/load entry points:
 *   saves93_save(slot, &ctx)   -> osk_app_saves_make(), async write by worker
 *   saves93_start_load(slot)   -> osk_save_io_read(), applied in saves93_frame
 *   saves93_handle_io()        -> used internally; exposed for custom loops
 *   saves93_io_busy()          -> osk_save_io_busy() || pending read ||
 *                                 osk_app_saves_busy(), for ctx.io_busy
 *
 * No changes are required outside this header; the functions above are the
 * intended calls from the CTR loop/menu glue.
 */
#ifndef OSK_CTR_SAVES93_H
#define OSK_CTR_SAVES93_H

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app/app.h"
#include "app/app_saves.h"
#include "chargen/chargen.h"
#include "core/log.h"
#include "core/profile.h"
#include "dialogue/dialogue.h"
#include "game/settings.h"
#include "game/stats.h"
#include "platform/file.h"
#include "quest/quest.h"
#include "save/save.h"
#include "ui/ui.h"
#include "ui/ui_console.h"
#include "ui/ui_data.h"

#ifndef SAVES93_DIR
#define SAVES93_DIR "sdmc:/3ds/OpenSK/saves/"
#endif
#ifndef SAVES93_ROOT
#define SAVES93_ROOT "sdmc:/3ds/OpenSK/"
#endif
#ifndef SAVES93_IMAGE_CAP
#define SAVES93_IMAGE_CAP (4u << 20) /* same headroom as main_vita.c IMG_CAP */
#endif
#ifndef SAVES93_PERSIST_SETTINGS
#define SAVES93_PERSIST_SETTINGS 1 /* settings.oss load/save; 0 = frontend owns settings */
#endif
#ifndef SAVES93_NEWGAME_CAPTURE
#define SAVES93_NEWGAME_CAPTURE 1 /* keep the boot state for title New Game */
#endif

typedef struct CtrSaves93 {
    int inited;
    int save_ok;
    u32 settings_failed;   /* consecutive settings.oss write failures (retry three times) */
    u8 *newgame;           /* state right after app init = "New Game" */
    u32 newgame_size;
    int played;            /* an image/new game is loaded (saves allowed) */
    int settings_dirty;
    int pending_slot;      /* slot of an in-flight READ (-1 none) */
    int quit;
    OskUiContext frame_ctx; /* copy of the last frame context (app_saves keeps the pointer) */
    OskSaveReload death;   /* last saves tried after death */
    void (*loaded_fn)(void *user);
    void *loaded_user;
    void (*quit_fn)(void *user);
    void *quit_user;
} CtrSaves93;

static CtrSaves93 saves93 = {.pending_slot = -1};

static int saves93_handle_io(void);
static int saves93_start_load(int slot);
static void saves93_apply_settings(void);
static void saves93_request_quit(void);

/* ------------------------------------------------------------------ queries */

static int saves93_initialized(void) { return saves93.inited; }
static int saves93_quit_requested(void) { return saves93.quit; }
static int saves93_pending_load(void) { return saves93.pending_slot >= 0; }
static int saves93_pending_slot(void) { return saves93.pending_slot; }
static int saves93_played(void) { return saves93.played; }
/* Mark that a game is running (play56 starts in the world without going
 * through OSK_UI_ACT_NEW_GAME).  0 = title / no game to save. */
static void saves93_set_played(int played) { saves93.played = played != 0; }
static int saves93_io_busy(void) {
    return saves93.pending_slot >= 0 || osk_save_io_busy() || osk_app_saves_busy();
}

static void saves93_set_loaded_hook(void (*fn)(void *), void *user) {
    saves93.loaded_fn = fn;
    saves93.loaded_user = user;
}

static void saves93_set_quit_hook(void (*fn)(void *), void *user) {
    saves93.quit_fn = fn;
    saves93.quit_user = user;
}

static void saves93_request_quit(void) {
    if (saves93.quit) return;
    saves93.quit = 1;
    OSK_LOGI("CTR93 quit requested");
    if (saves93.quit_fn) saves93.quit_fn(saves93.quit_user);
}

static int saves93_file_present(const char *path) {
    OskFile f;
    if (osk_file_open(&f, path) != OSK_OK) return 0;
    osk_file_close(&f);
    return 1;
}

/* ------------------------------------------------------------------ context */

static void saves93_choose(u32 i) { (void)osk_dialogue_choose(i); }

static const OskUiTalk *saves93_talk(void) {
    static OskUiTalk t;
    const OskDialogueView *v = osk_dialogue_view();
    if (!v) return NULL;
    t = (OskUiTalk){
        .active = osk_dialogue_active(),
        .speaking = v->speaking,
        .speaker = v->speaker_name,
        .line = v->line,
        .turn = v->turn,
        .n = v->nchoices,
        .choices = v->choices,
        .fresh = v->choice_new,
        .choose = saves93_choose,
        .skip = osk_dialogue_skip,
        .leave = osk_dialogue_leave,
    };
    return &t;
}

static const char *saves93_race_name(u32 form) {
    int i = osk_cg_ready() ? osk_cg_race_find(form) : -1;
    const OskCgRace *r = i >= 0 ? osk_cg_race((u32)i) : NULL;
    return r ? osk_cg_str(r->name) : "";
}

/* Same fields as main_vita.c's ui_context().  Caller sets map_shown / local
 * after building it for a map screen.  Null scene leaves the context empty. */
static void saves93_ui_context(OskUiContext *c, const OskAppFrame *F) {
    if (!c) return;
    memset(c, 0, sizeof *c);
    if (!F) return;
    memcpy(c->player_pos, F->player_pos, sizeof c->player_pos);
    const f32 fx = -F->view.view[8], fy = -F->view.view[9];
    c->player_heading = atan2f(fx, fy);
    c->world_form = F->interior ? 0x3Cu : F->location_form;
    c->interior_cell = F->interior ? F->location_form : 0u;
    memcpy(c->map_pos, F->map_pos, sizeof c->map_pos);
    c->map_heading = F->map_heading;
    c->map_world = F->map_world;
    c->no_travel = osk_app_no_travel();
    c->place = osk_app_place();
    c->hour = F->hour;
    c->day = F->day;
    c->race_name = saves93_race_name;
    c->playtime_ms = osk_app_playtime_ms();
    c->quests = osk_quest_app_sys();
    c->skills = osk_app_player_skills();
    c->level_up = osk_app_level_up;
    c->take_perk = osk_app_take_perk;
    c->has_perk = osk_app_has_perk;
    c->train = osk_app_train;
    c->crafted = osk_app_crafted;
    c->picked = osk_app_lock_picked;
    c->pick_broke = osk_app_pick_broke;
    c->take_book = osk_app_take_book;
    c->magic = osk_app_ui_magic();
    c->talk = saves93_talk();
    const OskCgLook *look = osk_app_player_look();
    c->player_name = look ? look->name : NULL;
    const OskAppCombatInfo *ci = osk_app_combat_info();
    if (ci) {
        memcpy(c->av, ci->av, sizeof c->av);
        memcpy(c->av_max, ci->av_max, sizeof c->av_max);
    }
    c->io_busy = saves93_io_busy();
    c->dragon_souls = osk_app_dragon_souls();
    c->player_race = osk_app_player_race();
    c->in_faction = osk_app_player_in_faction;
    c->get_av = osk_app_player_get_av;
    c->perks = osk_app_player_perks();
}

/* ------------------------------------------------------------------ settings */

static void saves93_apply_settings(void) {
    const OskUiSettings *st = osk_ui_settings();
    if (!st) return;
    const OskAppOptions o = {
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
        .fov = st->fov,
    };
    osk_app_apply_options(&o);
}

static void saves93_flush_settings(void) {
#if SAVES93_PERSIST_SETTINGS
    if (!saves93.settings_dirty || osk_save_io_busy()) return;
    u32 cap = 0;
    u8 *img = osk_app_saves_image(&cap);
    const u32 n = img ? osk_ui_settings_image(img, cap) : 0;
    if (n && osk_save_io_write(OSK_SAVE_SLOT_SETTINGS, img, n) == OSK_OK) saves93.settings_dirty = 0;
#else
    saves93.settings_dirty = 0;
#endif
}

static void saves93_map_extra(void *user, OskSaveWriter *w) {
    (void)user;
    osk_ui_map_write_chunk(w);
}

static int saves93_save_now(int reason) { return osk_app_saves_now((OskAutosaveReason)reason); }

/* ------------------------------------------------------------------ load/save */

static bool saves93_continuing;
static void saves93_load_failed(OskResult r) {
    if (saves93_continuing) return; /* older slot may still be usable */
    static const char *const ok[] = {"Ok"};
    const char *msg = r == OSK_ERR_UNSUPPORTED
                          ? L93(newer_save)
                          : r == OSK_ERR_FORMAT ? ui_text("sSaveGameCorruptMenuMessage", L93(bad_save))
                                                : ui_text("sSaveGameDeviceError", L93(save_error));
    if (!osk_ui_box(msg, ok, 1, NULL, NULL)) osk_app_message(msg);
}

static int saves93_apply_image(const void *data, u32 size, const char *what) {
    if (!data || !size) {
        saves93_load_failed(OSK_ERR_FORMAT);
        return 0;
    }
    const OskResult r = osk_app_load_state(data, size);
    if (r != OSK_OK) {
        OSK_LOGW("save: %s: %s", what ? what : "load",
                 r == OSK_ERR_FORMAT ? "corrupt" : r == OSK_ERR_UNSUPPORTED ? "from a newer version" : "its location is not in the data");
        saves93_load_failed(r);
        return 0;
    }
    OskSaveImage img;
    if (osk_save_parse(data, size, &img) == OSK_OK) osk_ui_map_read_chunk(&img);
    title123_start(false);
    osk_ui_open(OSK_UI_NONE);
    osk_app_pause(0);
    saves93.played = 1;
    OSK_LOGI("save: loaded %s (%u bytes)", what ? what : "GAME", (unsigned)size);
    osk_save_autosave_drop();
    if (saves93.loaded_fn) saves93.loaded_fn(saves93.loaded_user);
    return 1;
}

/* Queues the worker read.  The result arrives in saves93_handle_io() /
 * saves93_frame(); nothing is applied synchronously. */
static int saves93_start_load(int slot) {
    if (!saves93.inited) return 0;
    if (slot < 0 || slot >= OSK_SAVE_TOTAL_SLOTS || slot == OSK_SAVE_SLOT_SETTINGS) return 0;
    if (osk_save_io_read(slot) == OSK_OK) {
        saves93.pending_slot = slot;
        OSK_LOGI("save: load requested slot %d", slot);
        if (slot == OSK_SAVE_SLOT_QUICK) osk_app_message(ui_text("sQuickLoading", L93(quick_load)));
        return 1;
    }
    osk_app_message(ui_text("sSaveGameDeviceError", L93(save_error)));
    return 0;
}

/* Async manual save: 1 queued, 0 card/save worker busy, -1 refused. */
static int saves93_save(int slot, const OskUiContext *ctx) {
    if (!saves93.inited || !ctx) return -1;
    const int r = osk_app_saves_make(slot, ctx);
    if (r == 0) osk_app_message(ui_text("sCantSaveNow", L93(cant_save)));
    else if (r > 0) OSK_LOGI("save: slot %d queued", slot);
    return r;
}

/* Polls the save worker.  Returns 1 if a load succeeded this call, -1 if a
 * load failed, 0 otherwise (writes/scans/settings are handled silently). */
static int saves93_handle_io(void) {
    if (!saves93.inited) return 0;
    OskSaveIoResult r;
    if (!osk_save_io_poll(&r)) return 0;
    int ret = 0;
    if (r.op == OSK_SAVE_OP_WRITE && r.slot == OSK_SAVE_SLOT_SETTINGS) {
        if (r.result == OSK_OK) saves93.settings_failed = 0;
        else if (++saves93.settings_failed < 3u) saves93.settings_dirty = 1;
        else OSK_LOGW("save: the settings could not be written (%d)", (int)r.result);
    } else if (r.op == OSK_SAVE_OP_WRITE) {
        osk_app_saves_written(&r);
    } else if (r.op == OSK_SAVE_OP_READ && r.slot != OSK_SAVE_SLOT_SETTINGS) {
        OSK_LOGI("save: read slot %d %u bytes in %u us (worker) -> %d", r.slot, (unsigned)r.size, (unsigned)r.io_us, (int)r.result);
        saves93.pending_slot = -1;
        int ok = 0;
        if (r.result == OSK_OK) {
            const u64 t0 = osk_time_us();
            ok = saves93_apply_image(r.data, r.size, r.slot == OSK_SAVE_SLOT_QUICK ? "QUICK SAVE" : "GAME");
            OSK_LOGI("save: apply %u us (game thread)", (unsigned)(osk_time_us() - t0));
        } else {
            saves93_load_failed(r.result);
        }
        if (!ok) osk_save_reload_failed(&saves93.death);
        ret = ok ? 1 : -1;
    }
    if (r.op != OSK_SAVE_OP_READ) osk_app_saves_index(osk_save_io_max_index());
    return ret;
}

static bool saves93_continue(void) {
    if (!saves93.save_ok) return false;
    while (osk_save_io_busy()) {
        if (!aptMainLoop()) return false;
        saves93_handle_io();
        gspWaitForVBlank();
    }
    for (int slot=osk_save_io_latest();slot>=0;slot=osk_save_io_latest_before(slot)) {
        if (!saves93_start_load(slot)) break;
        int loaded=0;
        saves93_continuing=true;
        while (!loaded && aptMainLoop()) {
            loaded=saves93_handle_io();
            if (!loaded) gspWaitForVBlank();
        }
        saves93_continuing=false;
        OSK_LOGI("CTR93 continue slot %d result %d",slot,loaded);
        if (loaded>=0) return loaded>0;
    }
    OSK_LOGW("CTR93 continue no usable save");
    return false;
}

/* ------------------------------------------------------------- system / quit */

/* One message the console or a script left for the program around the game.
 * Mirrors main_vita.c: quit exits the app loop, load closes the console,
 * unpauses and starts the async READ. */
static int saves93_system_tick(void) {
    if (!saves93.inited) return 0;
    int slot = 0;
    const int what = osk_app_take_system_request(&slot);
    if (what == OSK_APP_SYS_QUIT) {
        OSK_LOGI("system: quit requested");
        saves93_request_quit();
        return 1;
    }
    if (what == OSK_APP_SYS_LOAD) {
        OSK_LOGI("system: load slot %d requested", slot);
        if (osk_console_is_open()) osk_console_open(0);
        osk_app_pause(0);
        saves93_start_load(slot);
        return 1;
    }
    return 0;
}

/* Dev console overlay (L+R+SELECT).  Feed the same mutable input as the game:
 * returns 1 while the console owns the pad (in is zeroed), 0 otherwise. */
static int saves93_console_frame(OskInput *in, f32 dt) {
    if (in && (in->buttons & (OSK_BTN_L | OSK_BTN_R)) == (OSK_BTN_L | OSK_BTN_R) &&
        (in->pressed & OSK_BTN_SELECT)) {
        osk_console_toggle();
        osk_app_pause(osk_console_is_open());
        in->pressed &= ~(u32)OSK_BTN_SELECT;
        OSK_LOGI("console: %s", osk_console_is_open() ? "open" : "closed");
    }
    if (!osk_console_is_open()) return 0;
    if (in) {
        osk_console_update(in, dt > 0.1f ? 0.1f : (dt > 0.f ? dt : 0.f));
        memset(in, 0, sizeof *in);
    }
    if (!osk_console_is_open() && !osk_ui_active() && saves93.pending_slot < 0) osk_app_pause(0);
    return 1;
}

/* Optional in-game quick keys from main_vita.c: SELECT+START debug HUD,
 * L+START quicksave, R+START quickload.  Call only with no menu/dialogue/magic
 * menu open; returns 1 when it consumed START. */
static int saves93_shortcuts(OskInput *in, const OskUiContext *ctx) {
    if (!in || !saves93.inited) return 0;
    if (!(in->pressed & OSK_BTN_START)) return 0;
    if (in->buttons & OSK_BTN_SELECT) {
        OskUiSettings *st = osk_ui_settings();
        if (st) {
            st->hud = !st->hud;
            saves93.settings_dirty = 1;
        }
    } else if (in->buttons & OSK_BTN_L) {
        osk_app_saves_quick();
    } else if (in->buttons & OSK_BTN_R) {
        const OskSaveSlotInfo *qi = osk_save_io_slot(OSK_SAVE_SLOT_QUICK);
        if (qi && qi->valid) saves93_start_load(OSK_SAVE_SLOT_QUICK);
        else osk_app_message(ui_text("sSaveNotAvailable", L93(no_save)));
    } else {
        return 0;
    }
    (void)ctx;
    in->pressed &= ~(u32)OSK_BTN_START;
    in->buttons &= ~(u32)OSK_BTN_START;
    in->pressed &= ~(u32)OSK_BTN_SELECT;
    in->buttons &= ~(u32)OSK_BTN_SELECT;
    return 1;
}

/* Optional death flow from main_vita.c's death_frame(): after the death
 * camera the newest save loads, older ones on failure, title when none left. */
static void saves93_death_tick(int input_owned) {
    if (!saves93.inited) return;
    if (saves93.pending_slot >= 0 && !saves93.death.reading) return; /* a manual load was picked meanwhile */
    int slot = -1;
    const OskReloadStep st = osk_save_reload_tick(&saves93.death, osk_app_death_over() && !input_owned, &slot);
    if (st == OSK_RELOAD_READING) {
        OSK_LOGI("death: loading slot %d", slot);
        saves93.pending_slot = slot;
    } else if (st == OSK_RELOAD_NONE_LEFT) {
        OSK_LOGI("death: no save to load: title screen");
        osk_ui_open(OSK_UI_TITLE);
        osk_app_pause(1);
    }
}

/* --------------------------------------------------------------- UI events */

static int saves93_event(OskUiEvent ev, const OskUiContext *c) {
    switch (ev.action) {
    case OSK_UI_ACT_RESUME:
        osk_app_pause(0);
        return 1;
    case OSK_UI_ACT_NEW_GAME: {
        if (saves93.played && saves93.newgame && saves93.newgame_size) {
            if (!saves93_apply_image(saves93.newgame, saves93.newgame_size, "NEW GAME")) return 0;
        } else if (saves93.played) {
            OSK_LOGW("save: New Game without a boot snapshot: quests reset only");
            osk_ui_open(OSK_UI_NONE);
            osk_app_pause(0);
        } else {
            osk_ui_open(OSK_UI_NONE);
            osk_app_pause(0);
        }
        memset(&saves93.death, 0, sizeof saves93.death);
        osk_ui_map_reset_discovered();
        {
            const int intro = !saves93_file_present(SAVES93_ROOT "riverwood_start.txt");
            osk_app_new_game(intro);
            title123_start(intro);
            osk_stats_reset();
            saves93.played = 1;
            osk_app_set_player_look(NULL);
            if (!intro) osk_app_request_race_menu(1);
        }
        return 1;
    }
    case OSK_UI_ACT_MAGIC:
        osk_app_pause(0);
        osk_app_magic_menu();
        return 1;
    case OSK_UI_ACT_RACE_MENU:
        osk_ui_open(OSK_UI_NONE);
        osk_app_pause(0);
        osk_app_request_race_menu(0);
        return 1;
    case OSK_UI_ACT_CONTINUE:
    case OSK_UI_ACT_LOAD:
        return saves93_start_load(ev.slot);
    case OSK_UI_ACT_SAVE:
        if (!c) return 0;
        if (!osk_app_saves_make(ev.slot, c)) osk_app_message(ui_text("sCantSaveNow", L93(cant_save)));
        if (!osk_ui_active()) osk_app_pause(0);
        return 1;
    case OSK_UI_ACT_FAST_TRAVEL: {
        const OskUiMarker *m = NULL;
        osk_app_pause(0);
        if ((u32)ev.slot < osk_ui_map_markers(&m) && m)
            osk_app_fast_travel(m[ev.slot].at.world, m[ev.slot].at.arrive, m[ev.slot].at.heading); /* (saves first) */
        return 1;
    }
    case OSK_UI_ACT_WAIT_BEGIN:
        osk_save_request_autosave((ev.slot & OSK_UI_HOUR_ASLEEP) ? OSK_AUTOSAVE_REST : OSK_AUTOSAVE_WAIT);
        return 1;
    case OSK_UI_ACT_WAIT_HOUR:
        osk_app_hour_passes(ev.slot & OSK_UI_HOUR_ASLEEP, ev.slot & OSK_UI_HOUR_FIRST, ev.slot & OSK_UI_HOUR_LAST);
        return 1;
    case OSK_UI_ACT_QUIT_TITLE:
        saves93_request_quit();
        return 1;
    case OSK_UI_ACT_EXIT:
        saves93_request_quit();
        return 1;
    case OSK_UI_ACT_OPTIONS_CHANGED:
        saves93_apply_settings();
        saves93.settings_dirty = 1;
        return 1;
    default:
        return 0;
    }
}

/* --------------------------------------------------------------- lifecycle */

/* Init order: osk_app_init() and osk_ui_init() (setup84) must already have
 * run.  save_dir may be NULL for SAVES93_DIR; it must end with '/' (a missing
 * one is appended).  Returns 1 when the save worker is ready. */
static int saves93_init(const char *save_dir) {
    if (saves93.inited) return saves93.save_ok;
    memset(&saves93, 0, sizeof saves93);
    saves93.pending_slot = -1;
    saves93.inited = 1;

    const char *src = save_dir && save_dir[0] ? save_dir : SAVES93_DIR;
    char dir[256];
    size_t n = strlen(src);
    if (n >= sizeof dir - 2) {
        OSK_LOGE("save: directory path too long (%u)", (unsigned)n);
        saves93.inited = 0;
        return 0;
    } else {
        memcpy(dir, src, n);
    }
    if (!n || dir[n - 1] != '/') dir[n++] = '/';
    dir[n] = 0;

    osk_app_saves_init(NULL, SAVES93_IMAGE_CAP, saves93_map_extra, NULL);
    osk_app_set_save_now(saves93_save_now);
    osk_ui_set_notice(osk_app_message);
    {
        u32 cap = 0;
        if (!osk_app_saves_image(&cap)) OSK_LOGW("save: no memory for the save image buffer");
    }

    const OskResult ir = osk_save_io_init(dir, SAVES93_IMAGE_CAP);
    saves93.save_ok = ir == OSK_OK;
    if (ir != OSK_OK) OSK_LOGE("save: worker init failed (%d) for %s", (int)ir, dir);

#if SAVES93_PERSIST_SETTINGS
    osk_ui_settings_from_ini(osk_settings_ini());
    {
        char path[320];
        osk_save_slot_path(OSK_SAVE_SLOT_SETTINGS, path, sizeof path);
        u32 cap = 0;
        u8 *img = osk_app_saves_image(&cap);
        const s64 len = img ? osk_save_read_file(path, img, cap) : -1; /* load time: small sync read */
        if (len > 0 && osk_ui_settings_from_image(img, (u32)len)) OSK_LOGI("save: settings loaded (%s)", path);
        else if (len == 0 || len == OSK_ERR_FORMAT || len == OSK_ERR_UNSUPPORTED)
            OSK_LOGI("save: no usable settings.oss, defaults");
        else if (len < 0 && len != OSK_ERR_NOT_FOUND)
            OSK_LOGW("save: settings.oss read failed (%d)", (int)len);
    }
#endif
    saves93_apply_settings();

#if SAVES93_NEWGAME_CAPTURE
    saves93.newgame = (u8 *)malloc(SAVES93_IMAGE_CAP);
    if (saves93.newgame) {
        OskSaveMeta m;
        memset(&m, 0, sizeof m);
        m.label = L93(new_game);
        m.flags = OSK_SAVEF_NEW_GAME;
        const u64 t0 = osk_time_us();
        saves93.newgame_size = osk_app_save_state(saves93.newgame, SAVES93_IMAGE_CAP, &m, NULL, NULL);
        OSK_LOGI("save: new-game snapshot %u bytes in %u us", (unsigned)saves93.newgame_size,
                 (unsigned)(osk_time_us() - t0));
        if (saves93.newgame_size) {
            u8 *fit = (u8 *)realloc(saves93.newgame, saves93.newgame_size);
            if (fit) saves93.newgame = fit;
        } else {
            free(saves93.newgame);
            saves93.newgame = NULL;
        }
    } else {
        OSK_LOGW("save: no memory for the new-game snapshot");
    }
#endif

    OSK_LOGI("save: CTR save dir %s, image cap %u bytes, worker %s", dir, (unsigned)SAVES93_IMAGE_CAP,
             saves93.save_ok ? "ok" : "FAILED");
    osk_save_io_scan();
    return saves93.save_ok;
}

/* Per-frame hook.  ctx may be NULL only while there is no menu/context yet;
 * off = 1 means no game to save (title, capture, scripted run).  Returns 1 if
 * a load succeeded this frame, -1 if one failed, 0 otherwise. */
static int saves93_frame(const OskUiContext *ctx, const OskAppFrame *F, f32 real_dt, int off) {
    if (!saves93.inited) return 0;
    int loaded = saves93_handle_io();
    saves93_system_tick();
    if (!saves93.quit) {
        if (ctx) saves93.frame_ctx = *ctx; /* keep valid for osk_app_saves_now() after this call */
        const f32 real_s = real_dt > 0.f ? real_dt : 0.f;
        const OskAppSavesFrame sf = {
            ctx ? &saves93.frame_ctx : NULL,
            real_s,
            F ? (int)F->transition : (int)OSK_APP_TRANSITION_NONE,
            saves93.pending_slot >= 0,
            off || !ctx || !F || !saves93.played,
        };
        osk_app_saves_frame(&sf);
    }
    saves93_flush_settings();
    return loaded;
}

static void saves93_shutdown(void) {
    if (!saves93.inited) return;
    if (saves93.settings_dirty && saves93.save_ok) {
        OskSaveIoResult result;
        while (osk_save_io_busy() && !osk_save_io_poll(&result)) svcSleepThread(1000000);
        saves93_flush_settings();
    }
    osk_save_io_shutdown();
    osk_app_saves_shutdown();
#if SAVES93_NEWGAME_CAPTURE
    if (saves93.newgame) {
        free(saves93.newgame);
        saves93.newgame = NULL;
    }
    saves93.newgame_size = 0;
#endif
    osk_app_set_save_now(NULL);
    saves93.pending_slot = -1;
    saves93.save_ok = 0;
    saves93.inited = 0;
}

#endif /* OSK_CTR_SAVES93_H */
