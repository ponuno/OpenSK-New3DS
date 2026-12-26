/* Real OSK_UI_TALK overlay on CTR: Skyrim's original dialoguemenu SWF over
 * the running game, matching main_vita.c's ui_talk()/osk_ui_swf_overlay flow.
 *
 * Include ONLY after movie84.h (it reuses movie84's SWF host, pages84 and
 * stream84).  The movie is updated before osk_app_frame so its callbacks can
 * drive the conversation and consume the buttons it used from in->pressed.
 * Drawing happens inside land_draw() just before C3D_FrameEnd(): no clear and
 * no FrameEnd here, and never begin84()/end84().
 *
 * Integration:
 *   play.h (after #include "movie84.h"):
 *       #include "dialogue93.h"
 *       ... in play_tick(), before scene=osk_app_frame(&input, 1.f/30):
 *       dialogue93_before_app_frame(&input, 1.f/30);
 *   land_gpu.h (before land_draw, because this header comes after it):
 *       static void dialogue93_before_frame_end(void);
 *       ... immediately before C3D_FrameEnd(GX_CMDLIST_FLUSH) in land_draw:
 *       dialogue93_before_frame_end();
 *   Also call dialogue93_before_app_frame(&input, dt) before osk_app_frame
 *   in town.h::step_input and main.c's simulate() loop if those runs should
 *   show the overlay too (forward declare it where included before movie84.h).
 */
#ifndef OSK_CTR_DIALOGUE93_H
#define OSK_CTR_DIALOGUE93_H

#include "dialogue/dialogue.h"

static void dialogue93_choose(u32 i) { osk_dialogue_choose(i); }

/* Same bridge and callbacks as main_vita.c's ui_talk(). */
static const OskUiTalk *dialogue93_talk(void) {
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
        .choose = dialogue93_choose,
        .skip = osk_dialogue_skip,
        .leave = osk_dialogue_leave,
    };
    return &t;
}

static int dlg93_overlay;

static int talk_cursor93(const OskDialogueView *d) {
    if (d->speaking || !d->nchoices) return 0;
    if (dlg93_overlay && ui_swf.p && ui_swf.menu==&swf_menu_talk) {
        double i=swfm_getn("DialogueMenu_mc.TopicListHolder.List_mc.iScrollPosition");
        if (i>=0 && i<d->nchoices) return (int)i;
    }
    return (unsigned)d->selected<d->nchoices?d->selected:0;
}

/* Hit-test the displayed turn, never a new reply under the same finger. */
static void talk_touch93(touchPosition p) {
    const OskDialogueView *d=osk_dialogue_view();
    if (!d || !d->active || !talk_panel93.valid || d->turn!=talk_panel93.turn ||
        d->speaker!=talk_panel93.speaker) return;
    if (p.py>=199) {
        if (p.px<45) {
            if (d->speaking && talk_panel93.page) talk_panel93.page--;
            else if (!d->speaking && talk_panel93.first) talk_panel93.first-=TALK_ROWS93;
        } else if (p.px>=278) {
            if (talk_panel93.more) {
                if (d->speaking) talk_panel93.page++;
                else talk_panel93.first+=TALK_ROWS93;
            }
        } else if (p.px<147) osk_dialogue_leave();
        else if (d->speaking) osk_dialogue_skip();
        else if (talk_panel93.selected>=talk_panel93.first &&
                 talk_panel93.selected<talk_panel93.first+TALK_ROWS93 && d->nchoices)
            osk_dialogue_choose(talk_panel93.selected);
    } else if (!d->speaking && p.py>=TALK_Y93 && p.py<TALK_Y93+TALK_ROWS93*TALK_H93) {
        unsigned i=talk_panel93.first+(p.py-TALK_Y93)/TALK_H93;
        if (i<d->nchoices) osk_dialogue_choose(i);
    }
}

/* Entry hook: call before osk_app_frame() with the same mutable input and dt. */
static void dialogue93_before_app_frame(OskInput *in, f32 dt) {
    static OskUiContext ctx;
    const int wanted = osk_dialogue_active();
    const int can = osk_ui_swf_has(OSK_UI_TALK);
    /* SWF load/close creates, rewrites and deletes GPU pages (pages84).  The
     * previous GPU frame may still read them while they are queued, so fence
     * before the movie update can touch them.  This only runs while the
     * conversation overlay is wanted or alive. */
    if (dlg93_overlay || (wanted && can && osk_ui_screen() == OSK_UI_NONE))
        C3D_FrameSync();
    ctx = (OskUiContext){0};
    ctx.talk = dialogue93_talk();
    dlg93_overlay = osk_ui_swf_overlay(OSK_UI_TALK, wanted, in, &ctx, dt > 0.1f ? 0.1f : dt);
    if (osk_ui_screen() == OSK_UI_NONE) osk_ui_swf_tick();
}

/* Entry hook: call from land_draw() immediately before C3D_FrameEnd().
 * land_draw()'s acquire_frame() has already fenced the previous GPU frame
 * before this frame started, so writing stream84 here is safe. */
static void dialogue93_before_frame_end(void) {
    if (!dlg93_overlay || !acquired) return;
    /* The touch panel owns choices. Keep the movie live for D-pad input,
       but only composite speech over the top-screen scene. */
    const OskDialogueView *d=osk_dialogue_view();
    if (!d || !d->speaking) return;
    if (!stream84) stream84 = linearAlloc(sizeof *stream84);
    if (!stream84) return;

    C3D_RenderTarget *top = wide93_active ? wide93_top : screen.top;
    C3D_FrameDrawOn(top);
    C3D_BindProgram(&screen.shader);
    C3D_Mtx m;
    Mtx_Identity(&m);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, screen.matrix, &m);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO);
    /* land_draw's world layout, restored in case a pass changed it. */
    C3D_AttrInfo *attrs = C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attrs, 1, GPU_FLOAT, 4);
    AttrInfo_AddLoader(attrs, 2, GPU_FLOAT, 2);
    C3D_BufInfo *buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf, stream84->v, sizeof(RwVertex), 2, 0x10);
    BufInfo_Add(buf, stream84->uv, 8, 1, 2);
    vertices84 = start84 = texture84 = 0;

    text93_dialogue();
    osk_ui_swf_draw();
    batch84();
    if (vertices84) {
        static bool logged;
        if (!logged) OSK_LOGI("CTR93 dialoguemenu overlay vertices %u",(unsigned)vertices84);
        logged=true;
        GSPGPU_FlushDataCache(stream84->v, vertices84 * sizeof(RwVertex));
        GSPGPU_FlushDataCache(stream84->uv, vertices84 * 8);
    }
    C3D_TexBind(0, &maps[0].tex);
}

#endif
