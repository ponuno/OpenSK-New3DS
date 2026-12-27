/* Included after qcb_action in app.ctr.c; include from play.h for the
 * declaration. Run in a disposable replay, outdoors with live NPCs and
 * normal controls. The callback advances the actual game, including AI. */
#ifndef OSK_CTR_HOOKS_TEST93_H
#define OSK_CTR_HOOKS_TEST93_H

#include <stdbool.h>

bool ctr93_hooks_test(bool (*tick)(OskInput));
bool ctr125_try_lock(u32 ref);

#ifdef OSK_CTR_HOOKS93_H
/* Exercise the same gate as a door or chest, without bypassing the
 * interactive flag, key check or pick count by opening the movie directly. */
bool ctr125_try_lock(u32 ref) {
    return ref && !unlock(ref,1) && s_lock_ref==ref && s_lock_level==1;
}
/* Invoke the installed Papyrus bindings, including the quest state writes
 * and callback dispatch. A void native completing is not proof of an effect. */
static bool h93_native(const char *cls, const char *name, u32 ref, const OskScriptValue *args, u32 n) {
    OskScriptVM *vm = osk_quest_app_vm();
    void *user = NULL;
    OskScriptNativeFn fn = osk_script_native_fn(vm, cls, name, &user);
    OskScriptCall c = {.vm = vm, .self = ref ? osk_script_obj(ref, 0) : osk_script_none(),
                       .args = args, .argc = n, .native_id = osk_script_native_find(vm, cls, name)};
    if (fn && fn(&c, user) == OSK_SCRIPT_DONE) return true;
    OSK_LOGI("CTR93 hooks FAIL native %s.%s", cls, name);
    return false;
}

static bool h93_input(bool locked, bool menu) {
    OskInput in = {.lx = .5f, .ly = 1.f, .rx = -.5f, .ry = .25f,
                   .buttons = OSK_BTN_START | OSK_BTN_R | OSK_BTN_CROSS}, tmp;
    in.pressed = in.buttons;
    f32 dt = 1.f / 30;
    const OskInput *out = quest_filter_input(&in, &tmp, &dt);
    const u32 keys = locked ? 0 : menu ? in.buttons & ~(u32)OSK_BTN_START : in.buttons;
    return out->buttons == keys && out->pressed == keys && out->lx == (locked ? 0.f : in.lx) &&
           out->ly == (locked ? 0.f : in.ly) && out->rx == (locked ? 0.f : in.rx) && out->ry == (locked ? 0.f : in.ry);
}

static bool h93_controls(OskQuestSys *qs) {
    OskScriptValue off = osk_script_bool(0), on = osk_script_bool(1), menu[8];
    for (u32 i = 0; i < 8; i++) menu[i] = osk_script_bool(i == 5);
    bool locked = h93_native("Actor", "SetPlayerControls", 0x14, &off, 1) &&
                  (osk_quest_actor_state(qs, 0x14) & OSK_QAS_NO_PLAYER_CONTROLS) && h93_input(true, false);
    /* A Game mask update must neither unlock the actor nor be lost when
     * the actor lock is released. Always release both, even on failure. */
    bool overlap = h93_native("Game", "DisablePlayerControls", 0, menu, 8) &&
                   osk_quest_player_controls(qs) == OSK_QCTL_MENU && h93_input(true, true);
    bool partial = h93_native("Actor", "SetPlayerControls", 0x14, &on, 1) &&
                   !(osk_quest_actor_state(qs, 0x14) & OSK_QAS_NO_PLAYER_CONTROLS) && h93_input(false, true);
    bool restored = h93_native("Game", "EnablePlayerControls", 0, menu, 8) &&
                    !osk_quest_player_controls(qs) && !QG.controls && h93_input(false, false);
    const bool ok = locked && overlap && partial && restored;
    OSK_LOGI("CTR93 hooks controls %s lock %d overlap %d partial %d restore %d",
             ok ? "PASS" : "FAIL", locked, overlap, partial, restored);
    return ok;
}

static bool h93_scale(OskQuestSys *qs) {
    const u32 saved = osk_q_x(qs, 0x14, OSK_QX_SCALE);
    const f32 scale = osk_quest_ref_scale(qs, 0x14), height = A.player.height_scale;
    const f32 eye = osk_player_eye_height(&A.player), cap = osk_player_capsule(&A.player).height;
    OskScriptValue arg = osk_script_float(scale * 1.25f);
    bool applied = h93_native("ObjectReference", "SetScale", 0x14, &arg, 1);
    const f32 high = osk_player_eye_height(&A.player), tall = osk_player_capsule(&A.player).height;
    applied = applied && fabsf(osk_quest_ref_scale(qs, 0x14) - arg.v.f) < .001f &&
              high > eye && tall > cap && fabsf(high - eye * 1.25f) < .05f && fabsf(tall - cap * 1.25f) < .05f;
    arg = osk_script_float(scale);
    bool restored = h93_native("ObjectReference", "SetScale", 0x14, &arg, 1) &&
                    fabsf(osk_quest_ref_scale(qs, 0x14) - scale) < .001f &&
                    fabsf(osk_player_eye_height(&A.player) - eye) < .05f &&
                    fabsf(osk_player_capsule(&A.player).height - cap) < .05f;
    osk_q_x_set(qs, 0x14, OSK_QX_SCALE, saved); /* no explicit override if there was none */
    if (!restored) osk_player_set_height_scale(&A.player, height);
    OSK_LOGI("CTR93 hooks scale %s eye %.2f->%.2f capsule %.2f->%.2f restore %d",
             applied && restored ? "PASS" : "FAIL", (double)eye, (double)high, (double)cap, (double)tall, restored);
    return applied && restored;
}

static bool h93_move(bool (*tick)(OskInput)) {
    OskActorInfo a, start = {0};
    u32 slot = 0;
    f32 best = 1800.f;
    for (u32 i = 0; i < 64; i++) {
        if (!osk_actors_debug_info(i, &a) || !a.ref_id || a.dead || a.combat || a.talking || a.directed ||
            a.furn_state || a.ragdoll || a.hover || hooks93_move_find(a.ref_id) || script_move_of(a.ref_id, 0)) continue;
        const f32 d = hypotf(A.player.pos[0] - a.pos[0], A.player.pos[1] - a.pos[1]);
        if (d < 200.f || d >= best || fabsf(A.player.pos[2] - a.pos[2]) > 120.f || !cb_sees(a.pos, A.player.pos)) continue;
        start = a, slot = i, best = d;
    }
    const u32 ref = start.ref_id;
    if (!ref) { OSK_LOGI("CTR93 hooks movement FAIL no free visible NPC"); return false; }
    const f32 x = (A.player.pos[0] - start.pos[0]) / best, y = (A.player.pos[1] - start.pos[1]) / best;
    OskScriptValue dir[] = {osk_script_float(x), osk_script_float(y), osk_script_float(0.f)};
    OskScriptValue speed[] = {osk_script_float(180.f), osk_script_float(.25f)};
    bool ok = h93_native("Actor", "ForceMovementDirection", ref, dir, 3) &&
              h93_native("Actor", "ForceMovementSpeedRamp", ref, speed, 2);
    f32 along = 0.f;
    for (int i = 0; ok && i < 45 && along < 32.f; i++) {
        ok = tick((OskInput){0}) && osk_actors_debug_info(slot, &a) && a.ref_id == ref && !a.dead &&
             a.directed == 1 && (a.goal[0] - a.pos[0]) * x + (a.goal[1] - a.pos[1]) * y > 200.f;
        if (ok) along = (a.pos[0] - start.pos[0]) * x + (a.pos[1] - start.pos[1]) * y;
    }
    bool cleared = h93_native("Actor", "ClearForcedMovement", ref, NULL, 0) &&
                   osk_actors_debug_info(slot, &a) && a.ref_id == ref && !a.directed && !hooks93_move_find(ref);
    if (!cleared) hooks93_force_clear(ref);
    /* Normal AI can walk after release. Check ownership, not zero velocity. */
    if (ok && cleared) cleared = tick((OskInput){0}) && osk_actors_debug_info(slot, &a) &&
                                 a.ref_id == ref && !a.directed;
    ok = ok && along >= 32.f && cleared;
    OSK_LOGI("CTR93 hooks movement %s ref %08lx forward %.2f clear %d",
             ok ? "PASS" : "FAIL", (unsigned long)ref, (double)along, cleared);
    return ok;
}

bool ctr93_hooks_test(bool (*tick)(OskInput)) {
    OskQuestSys *qs = osk_quest_app_sys();
    if (!tick || !qs || !osk_quest_app_vm() || !A.player.settings || app_paused() || QG.race.open ||
        QG.controls || osk_quest_player_controls(qs) || (osk_quest_actor_state(qs, 0x14) & OSK_QAS_NO_PLAYER_CONTROLS) ||
        QG.ai_driven || QG.riding || QG.on_block || A.player.sneaking || osk_dialogue_active() || !h93_input(false, false)) {
        OSK_LOGI("CTR93 hooks FAIL replay not ready");
        return false;
    }
    return h93_controls(qs) && h93_scale(qs) && h93_move(tick);
}
#endif
#endif
