/* CTR Test 93 app integration hooks.
 *
 * Included by the temporary app.ctr.c immediately before qcb_action() (see
 * hooks93.patch).  These helpers implement app-side handlers that the CTR
 * build was missing while keeping the fidelity ledger intact: unsupported
 * actions still return 0 so they remain visible, only real game state is
 * changed here.
 *
 * The HUD and replay entry points are called from the CTR frontend.
 */
#ifndef OSK_CTR_HOOKS93_H
#define OSK_CTR_HOOKS93_H

#include "quest/quest_internal.h" /* distinguish an explicit SetScale from the placement default */

/* Same localized action and target as the game HUD, including crime and lock state. */
const char *ctr93_action_prompt(void) { return CB.prompt; }

/* Game.DisablePlayerControls and Actor.SetPlayerControls are independent.
 * The Actor native writes its saved flag AFTER dispatching the action. */
static u32 hooks93_control_mask(u32 disabled, int on) {
    const u32 all = OSK_QCTL_MOVEMENT | OSK_QCTL_FIGHTING | OSK_QCTL_CAMSWITCH | OSK_QCTL_LOOKING |
                    OSK_QCTL_SNEAKING | OSK_QCTL_MENU | OSK_QCTL_ACTIVATE | OSK_QCTL_JOURNAL;
    return on ? disabled : disabled | all;
}

static u32 hooks93_game_controls(u32 disabled) {
    const OskQuestSys *qs = osk_quest_app_sys();
    return hooks93_control_mask(disabled, !qs || !(osk_quest_actor_state(qs, 0x14u) & OSK_QAS_NO_PLAYER_CONTROLS));
}

static void hooks93_player_controls(int on) {
    const OskQuestSys *qs = osk_quest_app_sys();
    QG.controls = hooks93_control_mask(qs ? osk_quest_player_controls(qs) : 0, on);
}

/* ObjectReference.SetDestroyed / Actor state changes are stored by the quest
 * system (OSK_QAS_DESTROYED).  The app's ref-state queries below hide both
 * world references and actors in that state; ask world_enable to re-evaluate
 * loaded cells immediately instead of on its periodic fallback poll. */
static void hooks93_destroyed_changed(void) {
    osk_world_ref_state_changed();
}

/* ObjectReference.PlayImpactEffect(set, node, pick direction xyz, length,
 * apply rotation, local rotation).
 *
 * Actor node transforms are available from the actor module; world references
 * use their placement matrix, and a loaded actor without the named node uses
 * its body centre so a valid impact set still produces its effect.  The
 * temporary impact never leaves a hazard behind (lasts < 0). */
static int hooks93_impact(u32 ref, u32 set, u32 flags, const f32 *f, u32 nf, const char *node) {
    if (!ref || !set || !f || nf < 3) return 0;
    f32 m[12], at[3], dir[3];
    int have = 0;
    if (node && node[0] && osk_actors_node_xform(ref, osk_anim_name_hash(node), m)) {
        have = 1;
    } else {
        OskActorState as;
        if (osk_actors_get_loaded(ref, &as)) {
            memset(m, 0, sizeof m);
            m[0] = m[5] = m[10] = 1.f;
            const f32 tall = as.cap_height > 0.f ? as.cap_height : 128.f * (as.scale > 0.f ? as.scale : 1.f);
            m[3] = as.pos[0], m[7] = as.pos[1], m[11] = as.pos[2] + tall * 0.6f;
            have = 1;
        } else if (thing_matrix(ref, m)) {
            have = 1;
        }
    }
    if (!have) return 0;
    at[0] = m[3], at[1] = m[7], at[2] = m[11];
    dir[0] = f[0], dir[1] = f[1], dir[2] = f[2];
    if (flags & 1u) { /* apply the node/reference rotation to the pick direction */
        const f32 x = dir[0], y = dir[1], z = dir[2];
        dir[0] = m[0] * x + m[1] * y + m[2] * z;
        dir[1] = m[4] * x + m[5] * y + m[6] * z;
        dir[2] = m[8] * x + m[9] * y + m[10] * z;
    }
    const f32 l = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (l < 1e-4f) return 0;
    dir[0] /= l, dir[1] /= l, dir[2] /= l;
    return app_magic_impact(set, at, dir, 0u, 0, 1, 0u, -1.f);
}

/* ObjectReference.MoveToNode(target, node): when the target is a loaded actor
 * its named skeleton node is exact.  Other targets return 0 so the quest
 * module's placement fallback still moves the reference to the target. */
static int hooks93_move_to_node(u32 ref, u32 target, const char *node) {
    OskQuestSys *qs = osk_quest_app_sys();
    OskActorState ts;
    f32 m[12], p[3];
    if (!qs || !ref || ref == 0x14u || !target || ref == target || !node || !node[0]) return 0;
    if (!osk_actors_get_loaded(target, &ts) || !osk_actors_node_xform(target, osk_anim_name_hash(node), m)) return 0;
    p[0] = m[3], p[1] = m[7], p[2] = m[11];
    osk_quest_ref_place(qs, ref, p, ts.heading, DR.interior ? 0u : DR.cur_world, DR.interior ? DR.interior_cell : 0u);
    return 1;
}

/* ObjectReference.HasNode(name): loaded actors can be answered exactly from
 * their skeleton; other references fall back to the quest module's
 * loaded-reference answer. */
static int hooks93_has_node(u32 ref, const char *node, f32 *v) {
    OskActorState as;
    if (!ref || !node || !node[0] || !osk_actors_get_loaded(ref, &as)) return 0;
    f32 m[12];
    *v = osk_actors_node_xform(ref, osk_anim_name_hash(node), m) ? 1.f : 0.f;
    return 1;
}

/* Weather.GetSkyMode: 0 no sky, 1 interior, 2 skydome only (an interior with
 * "Show Sky"), 3 full sky.  Matches the renderer's sky pass decision. */
static int hooks93_sky_mode(f32 *v) {
    if (!A.env_ok) return 0;
    if (DR.interior) *v = A.env_state.sky_visible ? 2.f : 1.f;
    else *v = (osk_world_flags() & OSK_WRLD_NO_SKY) ? 0.f : 3.f;
    return 1;
}

/* ObjectReference.CanFastTravelToMarker(marker): the app knows whether travel
 * is currently allowed and whether the map marker was discovered.  Return 0
 * for forms the map does not know, so the quest module's condition 491
 * fallback can still answer. */
static int hooks93_can_fast_travel(u32 ref, f32 *v) {
    if (!ref) return 0;
    if (osk_app_no_travel()) { *v = 0.f; return 1; }
    const OskUiMarker *ms = NULL;
    const u32 n = osk_ui_map_markers(&ms);
    for (u32 i = 0; ms && i < n; i++)
        if (ms[i].at.ref == ref) { *v = ms[i].discovered ? 1.f : 0.f; return 1; }
    return 0;
}

/* ---- ObjectReference/Actor.SetScale, Actor.PlayIdleWithTarget and Actor.ForceMovement*.
 *
 * The quest module stores SetScale and dispatches forced movement to the app; these
 * app-side hooks apply it to the live game through the same actor directives and
 * movement data the package system uses.  Each frame, after the package and script
 * directives have been written, hooks93_frame() puts the forced movement/idle
 * directive back in place so a package does not cancel a scripted one-shot. */
#define HOOKS93_DEG 0.0174532925f
#define HOOKS93_MOVES 16
#define HOOKS93_IDLES 12

typedef struct Hook93Move {
    u32 ref;
    u8 on, has_dir, turn_mode; /* turn_mode: 0 rotation speed, 1 target angle, 2 target direction */
    f32 dir[3], dir_from[3], dir_to[3], dir_t, dir_dur;
    f32 speed, speed_from, speed_to, speed_t, speed_dur;
    f32 rot[3], rot_from[3], rot_to[3], rot_t, rot_dur;
    f32 heading, target_angle[3], target_dir[3];
} Hook93Move;

typedef struct Hook93Idle {
    u32 ref;
    u64 clip;
    f32 pos[3], heading;
    u8 on;
} Hook93Idle;

static Hook93Move s_h93_moves[HOOKS93_MOVES];
static Hook93Idle s_h93_idles[HOOKS93_IDLES];
static u32 s_h93_idle_at;

static f32 hooks93_wrap_pi(f32 a) {
    return remainderf(a, 6.2831853f);
}

/* ---- SetScale ---- */
static f32 hooks93_base_height(void);

static void hooks93_restore_height(void) {
    const OskQuestSys *qs = osk_quest_app_sys();
    const f32 scale = qs ? osk_quest_ref_scale(qs, 0x14u) : 1.f;
    osk_player_set_height_scale(&A.player, hooks93_base_height() * scale);
}

static int hooks93_scale_apply(u32 ref, const f32 *f, u32 nf) {
    if (!ref || !f || nf < 1 || !isfinite(f[0])) return 0;
    f32 s = f[0];
    if (s < 0.f) s = 0.f;
    if (s > 10.f) s = 10.f;
    if (ref == 0x14u) {
        /* The player's own body height drives the capsule, camera eye and combat body. */
        osk_player_set_height_scale(&A.player, hooks93_base_height() * s);
        return 1;
    }
    /* Actor visuals have no public setter. Combat reads the saved override
     * directly: a second, bounded cache lost it on load or eviction. */
    OskActorState as;
    return osk_actors_get(ref, &as) || osk_actors_base(ref);
}

/* Used by qcb_action's combat callers through hooks93.patch: the engine's size
 * multiplier was the ACHR XSCL until a script set another one. */
static f32 hooks93_actor_scale(u32 ref) {
    const OskQuestSys *qs = osk_quest_app_sys();
    if (qs && osk_q_x(qs, ref, OSK_QX_SCALE)) return osk_quest_ref_scale(qs, ref);
    return osk_actors_ref_scale(ref);
}

/* ---- Actor.PlayIdleWithTarget / Actor.PlayIdle clips ---- */
static u64 hooks93_idle_clip(u32 idle) {
    const OskQuestSys *qs = osk_quest_app_sys();
    if (!qs || !idle) return 0;
    const void *idlc = osk_quest_tables(qs)->idlc;
    if (!idlc) return 0;
    const u32 *row = (const u32 *)osk_rec_find(idlc, idle);
    u64 key = row ? ((u64)row[1] << 32) | row[0] : 0;
    if (key == osk_path_key("meshes/actors/character/animations/cartdriversway.hkx"))
        key = osk_path_key("meshes/actors/character/animations/cartdriveridlesway.hkx");
    return key;
}

static void hooks93_idle_drop(u32 ref) {
    for (u32 i = 0; i < HOOKS93_IDLES; i++)
        if (s_h93_idles[i].on && s_h93_idles[i].ref == ref) s_h93_idles[i].on = 0;
}

static int hooks93_play_idle_target(u32 ref, u32 idle, u32 target) {
    if (!ref || ref == 0x14u || !idle) return 0;
    OskActorState as;
    if (!osk_actors_get_loaded(ref, &as) || as.dead) return 0;
    const u64 clip = hooks93_idle_clip(idle);
    if (!clip || !osk_assets_find(clip, NULL)) return 0;
    f32 heading = as.heading;
    if (target && target != ref) {
        f32 p[3];
        int known = 0;
        if (target == 0x14u) memcpy(p, A.player.pos, 12), known = 1;
        else if (osk_actors_position(target, p, NULL)) known = 1;
        else {
            u32 w = 0, c = 0;
            known = script_ref_place(target, p, &w, &c) && space_is_here(w, c);
        }
        if (known) {
            const f32 dx = p[0] - as.pos[0], dy = p[1] - as.pos[1];
            if (dx * dx + dy * dy > 1.f) heading = atan2f(dx, dy);
        }
    }
    Hook93Idle *slot = NULL, *free_slot = NULL;
    for (u32 i = 0; i < HOOKS93_IDLES; i++) {
        if (s_h93_idles[i].on && s_h93_idles[i].ref == ref) { slot = &s_h93_idles[i]; break; }
        if (!s_h93_idles[i].on && !free_slot) free_slot = &s_h93_idles[i];
    }
    if (!slot) slot = free_slot ? free_slot : &s_h93_idles[s_h93_idle_at++ % HOOKS93_IDLES];
    memset(slot, 0, sizeof *slot);
    slot->ref = ref, slot->clip = clip, slot->heading = heading, slot->on = 1;
    memcpy(slot->pos, as.pos, 12);
    return 1;
}

/* ---- Actor.ForceMovement* / ForceTarget* / ClearForcedMovement ---- */
static Hook93Move *hooks93_move_find(u32 ref) {
    for (u32 i = 0; ref && i < HOOKS93_MOVES; i++)
        if (s_h93_moves[i].on && s_h93_moves[i].ref == ref) return &s_h93_moves[i];
    return NULL;
}

static Hook93Move *hooks93_move_get(u32 ref) {
    Hook93Move *slot = hooks93_move_find(ref);
    if (slot) return slot;
    for (u32 i = 0; i < HOOKS93_MOVES; i++)
        if (!s_h93_moves[i].on) {
            memset(&s_h93_moves[i], 0, sizeof s_h93_moves[i]);
            s_h93_moves[i].ref = ref, s_h93_moves[i].on = 1;
            return &s_h93_moves[i];
        }
    return NULL; /* don't strand another actor with a directive we can no longer clear */
}

static void hooks93_set_vec_ramp(f32 cur[3], const f32 to[3], f32 from[3], f32 dst[3], f32 *t, f32 *dur, f32 ramp) {
    if (ramp > 0.f) {
        memcpy(from, cur, 12);
        memcpy(dst, to, 12);
        *t = 0.f, *dur = ramp;
    } else {
        memcpy(cur, to, 12);
        *dur = 0.f;
    }
}

static int hooks93_force_apply(u32 ref, u32 kind, const f32 *f, u32 nf) {
    if (!ref || ref == 0x14u || !f) return 0;
    switch (kind) {
    case OSK_QMOVE_DIRECTION:
    case OSK_QMOVE_ROTATION_SPEED:
    case OSK_QMOVE_TARGET_ANGLE:
    case OSK_QMOVE_TARGET_DIRECTION:
        if (nf < 3 || !isfinite(f[0]) || !isfinite(f[1]) || !isfinite(f[2]) || (nf >= 4 && !isfinite(f[3]))) return 0;
        break;
    case OSK_QMOVE_SPEED:
    case OSK_QMOVE_TARGET_SPEED:
        if (nf < 1 || !isfinite(f[0]) || (nf >= 2 && !isfinite(f[1]))) return 0;
        break;
    default: return 0;
    }
    OskActorState as;
    if (!osk_actors_get(ref, &as) || osk_actors_is_dead(ref)) return 0;
    Hook93Move *m = hooks93_move_get(ref);
    if (!m) return 0;
    if (m->speed == 0.f && !m->has_dir && m->turn_mode == 0 && m->dir_dur == 0.f)
        m->heading = as.heading;
    hooks93_idle_drop(ref);
    switch (kind) {
    case OSK_QMOVE_DIRECTION: {
        f32 v[3] = {f[0], f[1], f[2]};
        const f32 ramp = nf >= 4 ? f[3] : 0.f;
        if (!m->has_dir || ramp <= 0.f) {
            memcpy(m->dir, v, 12);
            m->dir_dur = 0.f;
        } else hooks93_set_vec_ramp(m->dir, v, m->dir_from, m->dir_to, &m->dir_t, &m->dir_dur, ramp);
        m->has_dir = 1;
        return 1;
    }
    case OSK_QMOVE_SPEED:
    case OSK_QMOVE_TARGET_SPEED: {
        const f32 ramp = nf >= 2 ? f[1] : 0.f;
        if (ramp > 0.f) m->speed_from = m->speed, m->speed_to = f[0], m->speed_t = 0.f, m->speed_dur = ramp;
        else m->speed = f[0], m->speed_dur = 0.f;
        return 1;
    }
    case OSK_QMOVE_ROTATION_SPEED: {
        if (m->turn_mode) m->heading = as.heading;
        m->turn_mode = 0;
        f32 v[3] = {f[0], f[1], f[2]};
        const f32 ramp = nf >= 4 ? f[3] : 0.f;
        hooks93_set_vec_ramp(m->rot, v, m->rot_from, m->rot_to, &m->rot_t, &m->rot_dur, ramp > 0.f ? ramp : 0.f);
        return 1;
    }
    case OSK_QMOVE_TARGET_ANGLE:
        memcpy(m->target_angle, f, 12);
        m->turn_mode = 1;
        return 1;
    case OSK_QMOVE_TARGET_DIRECTION:
        memcpy(m->target_dir, f, 12);
        m->turn_mode = 2;
        return 1;
    default: return 0;
    }
}

static int hooks93_force_clear(u32 ref) {
    if (!ref || ref == 0x14u) return 0;
    Hook93Move *m = hooks93_move_find(ref);
    if (!m) return 1;
    OskActorState as;
    if (osk_actors_get_loaded(ref, &as)) {
        osk_actors_set_directive(ref, NULL);
        const OskCombatant *c = osk_combatant_get(ref);
        osk_actors_set_speed_mult(ref, c ? osk_combat_speed_mult(c->speed_mult + app_magic_av_bonus(ref, 30)) : 1.f);
    }
    memset(m, 0, sizeof *m);
    return 1;
}

static void hooks93_move_ramps(Hook93Move *m, f32 dt) {
    if (m->dir_dur > 0.f) {
        m->dir_t += dt;
        f32 u = m->dir_t / m->dir_dur;
        if (u >= 1.f) u = 1.f, m->dir_dur = 0.f;
        for (int k = 0; k < 3; k++) m->dir[k] = m->dir_from[k] + (m->dir_to[k] - m->dir_from[k]) * u;
    }
    if (m->speed_dur > 0.f) {
        m->speed_t += dt;
        f32 u = m->speed_t / m->speed_dur;
        if (u >= 1.f) u = 1.f, m->speed_dur = 0.f;
        m->speed = m->speed_from + (m->speed_to - m->speed_from) * u;
    }
    if (m->rot_dur > 0.f) {
        m->rot_t += dt;
        f32 u = m->rot_t / m->rot_dur;
        if (u >= 1.f) u = 1.f, m->rot_dur = 0.f;
        for (int k = 0; k < 3; k++) m->rot[k] = m->rot_from[k] + (m->rot_to[k] - m->rot_from[k]) * u;
    }
}

static void hooks93_forces_frame(f32 dt) {
    for (u32 i = 0; i < HOOKS93_MOVES; i++) {
        Hook93Move *m = &s_h93_moves[i];
        if (!m->on) continue;
        OskActorState as;
        if (!osk_actors_get_loaded(m->ref, &as)) continue;
        if (as.dead) { hooks93_force_clear(m->ref); continue; }
        hooks93_move_ramps(m, dt > 0.f ? dt : 0.f);
        if (m->turn_mode == 0 && fabsf(m->rot[2]) > 0.0001f)
            m->heading = hooks93_wrap_pi(m->heading + m->rot[2] * HOOKS93_DEG * dt);
        f32 facing = m->heading;
        if (m->turn_mode == 1) facing = m->target_angle[2] * HOOKS93_DEG;
        else if (m->turn_mode == 2) {
            const f32 l = hypotf(m->target_dir[0], m->target_dir[1]);
            if (l > 1e-4f) facing = atan2f(m->target_dir[0], m->target_dir[1]);
        }
        facing = hooks93_wrap_pi(facing);
        f32 mvx = 0.f, mvy = 0.f;
        if (m->has_dir) {
            const f32 l = hypotf(m->dir[0], m->dir[1]);
            if (l > 1e-4f) mvx = m->dir[0] / l, mvy = m->dir[1] / l;
        } else {
            mvx = sinf(facing), mvy = cosf(facing);
        }
        f32 spd = m->speed;
        if (spd < 0.f) spd = -spd, mvx = -mvx, mvy = -mvy;
        if (!isfinite(spd) || spd < 0.5f) spd = 0.f;
        OskActorDirective ad;
        memset(&ad, 0, sizeof ad);
        ad.kind = 1, ad.exact = 1, ad.still = 1, ad.radius = 48.f;
        if (spd > 0.f && fabsf(mvx) + fabsf(mvy) > 1e-4f) {
            f32 look = fmaxf(256.f, spd * 0.75f);
            if (look > 1024.f) look = 1024.f;
            ad.goal[0] = as.pos[0] + mvx * look, ad.goal[1] = as.pos[1] + mvy * look, ad.goal[2] = as.pos[2];
            ad.speed = spd >= 300.f ? 2 : spd >= 160.f ? 1 : 0;
            if (m->turn_mode != 0 || fabsf(m->rot[2]) > 0.0001f) ad.faces = 1, ad.heading = facing;
            osk_actors_set_directive(m->ref, &ad);
            const f32 base = (ad.speed == 2 ? 380.f : ad.speed == 1 ? 220.f : 95.f) * (as.scale > 0.f ? as.scale : 1.f);
            f32 k = base > 1.f ? spd / base : 1.f;
            if (!isfinite(k)) k = 1.f;
            if (k < 0.05f) k = 0.05f;
            else if (k > 10.f) k = 10.f;
            osk_actors_set_speed_mult(m->ref, k);
        } else {
            memcpy(ad.goal, as.pos, 12);
            if (m->turn_mode != 0 || fabsf(m->rot[2]) > 0.0001f) ad.faces = 1, ad.heading = facing;
            osk_actors_set_directive(m->ref, &ad);
            osk_actors_set_speed_mult(m->ref, 1.f);
        }
    }
}

static void hooks93_idles_frame(f32 dt) {
    (void)dt;
    for (u32 i = 0; i < HOOKS93_IDLES; i++) {
        Hook93Idle *s = &s_h93_idles[i];
        if (!s->on) continue;
        if (hooks93_move_find(s->ref) || script_move_of(s->ref, 0)) { s->on = 0; continue; }
        OskActorState as;
        if (!osk_actors_get_loaded(s->ref, &as) || as.dead) { s->on = 0; continue; }
        memcpy(s->pos, as.pos, 12);
        OskActorDirective ad;
        memset(&ad, 0, sizeof ad);
        ad.kind = 2, ad.idle_clip = s->clip, ad.loop = 1, ad.afoot = 1, ad.ease = 0.4f;
        memcpy(ad.anchor, s->pos, 12);
        memcpy(ad.goal, s->pos, 12);
        ad.anchor_rot[2] = s->heading;
        ad.heading = s->heading;
        osk_actors_set_directive(s->ref, &ad);
    }
}

/* Actor.ClearArrested: stop the app's arrest conversation/alarm for that guard (or for
 * the player, whom a guard was holding up). */
static int hooks93_arrest_clear(u32 ref) {
    if (!ref || !s_arrest.guard || (ref != 0x14u && ref != s_arrest.guard)) return 0;
    s_arrest.guard = 0;
    if (ref == 0x14u) app_crime_calm_guards();
    return 1;
}

/* The furniture a loaded actor uses, as the condition asks (0 = none). */
static int hooks93_furniture_ref(u32 ref, f32 *v) {
    if (!ref || !v || ref == 0x14u) return 0;
    for (u32 slot = 0; slot < 64; slot++) {
        OskActorInfo a;
        if (!osk_actors_debug_info(slot, &a)) continue;
        if (a.ref_id != ref) continue;
        const u32 f = a.furn_ref;
        memcpy(v, &f, sizeof f);
        return 1;
    }
    return 0;
}

static void hooks93_frame(f32 dt) {
    if (dt < 0.f) return;
    hooks93_forces_frame(dt);
    hooks93_idles_frame(dt);
}

static void hooks93_reset(void) {
    for (u32 i = 0; i < HOOKS93_MOVES; i++)
        if (s_h93_moves[i].on) hooks93_force_clear(s_h93_moves[i].ref);
    for (u32 i = 0; i < HOOKS93_IDLES; i++) if (s_h93_idles[i].on) {
        OskActorState as;
        if (osk_actors_get_loaded(s_h93_idles[i].ref, &as))
            osk_actors_set_directive(s_h93_idles[i].ref, NULL);
    }
    memset(s_h93_idles, 0, sizeof s_h93_idles);
    s_h93_idle_at = 0;
}

#endif /* OSK_CTR_HOOKS93_H */
