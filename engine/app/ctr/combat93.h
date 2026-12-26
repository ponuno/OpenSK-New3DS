/* CTR93 automated sword / stance / magic replay extension.
 *
 * Included after play.h's includes, so OskInput, OskAppFrame, the combat
 * info, inventory, body and magic app glue and land_capture are all visible.
 * The caller owns the frame loop:
 *
 *     for (unsigned t = 0; t < 295 && aptMainLoop(); t++) {
 *         OskInput in = {0};
 *         combat93_input(t, &in);          // before osk_app_frame for frame t
 *         const OskAppFrame *f = ...;      // real frame, then land_draw(f)
 *         int r = combat93_check(t + 1, f); // after frame t
 *         if (r) break;                    // 1 finished, -1 error
 *     }
 *
 * The sequence teleports to Riverwood's exterior spawn, waits for Alvor
 * (0x13482), draws the Iron Sword if needed, lands one real sword hit, swaps
 * the drawn weapon through Iron Greatsword (2H sword), Iron Battleaxe (2H
 * axe/hammer stance) and back to the Iron Sword, then puts Flames into the
 * left hand (keeping the sword in the right) and casts it.  Every phase uses
 * real engine calls, logs progress under CTR93, and captures frames with
 * land_capture.  It never exceeds 295 frames.
 */
#ifndef OSK_CTR_COMBAT93_H
#define OSK_CTR_COMBAT93_H

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "actor/actor.h"
#include "app/app.h"
#include "app/app_magic.h"
#include "core/log.h"
#include "game/player_body.h"
#include "inventory/inventory.h"
#include "ui/ui.h"
#include "ui/ui_swf_int.h"

#define CTR93_MAX_FRAMES 295u
#define CTR93_TARGET 0x00013482u /* Alvor, the Riverwood blacksmith used by the combat checks */
#define CTR93_IRON_SWORD 0x00012EB7u
#define CTR93_IRON_SHIELD 0x00012EB6u
#define CTR93_IRON_GREATSWORD 0x0001359Du
#define CTR93_IRON_BATTLEAXE 0x00013980u
#define CTR93_SPELL_FLAMES 0x00012FCDu
#define CTR93_SPELL_HEALING 0x00012FCCu

static const f32 ctr93_spawn[3] = {21600.f, -45600.f, -121.f};

enum {
    CTR93_WAIT = 0,
    CTR93_DRAW,
    CTR93_ATTACK,
    CTR93_GREATSWORD,
    CTR93_BATTLEAXE,
    CTR93_SWORD,
    CTR93_SPELL,
    CTR93_CAST
};

typedef struct Ctr93State {
    bool started, failed, target_seen;
    char reason[128];
    unsigned phase, phase_frames, frames;

    u32 hits0;
    f32 stamina0;
    bool sword_swing, sword_hit, sword_captured, combat_seen;

    bool swap_seen;
    unsigned swap_frame;
    bool great_ok, battle_ok, sword_ok, spell_ok;

    u32 spell_form;
    bool cast_seen, cast_spent, cast_captured;
    unsigned cast_frames;
    f32 magicka0, magicka_low;
} Ctr93State;

static Ctr93State ctr93;

static const char *ctr93_stance_name(OskBodyStance st) {
    switch (st) {
    case OSK_STANCE_1H: return "1h";
    case OSK_STANCE_FISTS: return "fists";
    case OSK_STANCE_GREATSWORD: return "greatsword";
    case OSK_STANCE_TWO_HANDED: return "two-handed";
    case OSK_STANCE_BOW: return "bow";
    default: return "?";
    }
}

static void ctr93_fail(const char *why) {
    if (ctr93.failed) return;
    ctr93.failed = true;
    snprintf(ctr93.reason, sizeof ctr93.reason, "%s", why ? why : "error");
}

static void ctr93_enter(unsigned phase) {
    ctr93.phase = phase;
    ctr93.phase_frames = 0;
    ctr93.swap_seen = false;
    ctr93.swap_frame = 0;
}

static OskBodyStance ctr93_stance(OskInvEquipStats *out) {
    OskInvEquipStats es;
    osk_inv_equip_stats(&es);
    if (out) *out = es;
    return osk_body_stance_of(es.weapon_anim, es.weapon != 0);
}

static bool ctr93_ensure_item(u32 form, const char *name) {
    OskInventory *inv = osk_inv_player();
    if (!inv) { ctr93_fail("no player inventory"); return false; }
    OskItemInfo it;
    if (!osk_items_get(form, &it) || it.kind != OSK_ITEM_WEAPON) {
        char msg[128];
        snprintf(msg, sizeof msg, "%s %08lx is not a weapon record", name, (unsigned long)form);
        ctr93_fail(msg);
        return false;
    }
    if (osk_inv_count(inv, form) > 0) return true;
    if (osk_inv_add(inv, form, 1, 0) <= 0) {
        char msg[128];
        snprintf(msg, sizeof msg, "could not add %s %08lx to the inventory", name, (unsigned long)form);
        ctr93_fail(msg);
        return false;
    }
    OSK_LOGI("CTR93 combat fixture added %08lx %s anim %u damage %.0f",
             (unsigned long)form, name, (unsigned)it.anim_type, (double)it.damage);
    return true;
}

static bool ctr93_equip_weapon(u32 form, OskBodyStance want) {
    OskInventory *inv = osk_inv_player();
    if (!inv || osk_inv_count(inv, form) <= 0) return false;
    if (!osk_inv_is_equipped(form)) {
        int idx = osk_inv_find(inv, form);
        if (idx < 0) return false;
        ui_inv_activate_stack((u32)idx);
    }
    OskInvEquipStats es;
    OskBodyStance st = ctr93_stance(&es);
    return es.weapon == form && st == want;
}

static u32 ctr93_equip_spell(void) {
    static const u32 prefer[] = {CTR93_SPELL_FLAMES, CTR93_SPELL_HEALING};
    for (unsigned i = 0; i < sizeof prefer / sizeof prefer[0]; i++)
        if (app_magic_concentration(prefer[i]) && app_magic_equip_spell(0, prefer[i])) return prefer[i];
    const OskUiMagic *magic = osk_app_ui_magic();
    if (!magic) return 0;
    OskUiSpell list[32];
    unsigned n = magic->list(list, 32);
    for (unsigned i = 0; i < n; i++) {
        if (list[i].kind != OSK_UI_SPELL || !list[i].form) continue;
        if (!app_magic_concentration(list[i].form)) continue;
        if (app_magic_equip_spell(0, list[i].form)) return list[i].form;
    }
    return 0;
}

static void ctr93_teleport_spawn(f32 heading) {
    osk_app_teleport(ctr93_spawn, heading);
}

/* Once the sword blow has landed, the stance and spell captures are not a
 * duel: keep the target from following while the player is set out again. */
static void ctr93_hold_safe(f32 heading) {
    OskActorState a;
    if (osk_actors_get_loaded(CTR93_TARGET, &a) && !a.dead)
        osk_actors_set_combat_target(CTR93_TARGET, NULL, 0.f);
    ctr93_teleport_spawn(heading);
}

static void ctr93_begin(void) {
    memset(&ctr93, 0, sizeof ctr93);
    ctr93.started = true;
    ctr93.spell_form = CTR93_SPELL_FLAMES;
    ctr93.phase = CTR93_WAIT;

    OskInventory *inv = osk_inv_player();
    const OskAppCombatInfo *c = osk_app_combat_info();
    if (!inv) { ctr93_fail("no player inventory"); return; }
    if (!c) { ctr93_fail("no combat info"); return; }
    if (c->dead) { ctr93_fail("player is dead at start"); return; }

    if (app_magic_hand_spell(0)) app_magic_equip_spell(0, 0);
    if (app_magic_hand_spell(1)) app_magic_equip_spell(1, 0);

    if (!ctr93_ensure_item(CTR93_IRON_SWORD, "Iron Sword") ||
        !ctr93_ensure_item(CTR93_IRON_GREATSWORD, "Iron Greatsword") ||
        !ctr93_ensure_item(CTR93_IRON_BATTLEAXE, "Iron Battleaxe"))
        return;
    if (!ctr93_equip_weapon(CTR93_IRON_SWORD, OSK_STANCE_1H)) {
        ctr93_fail("Iron Sword could not be equipped in the right hand");
        return;
    }
    if (osk_inv_count(inv, CTR93_IRON_SHIELD) > 0 && !osk_inv_is_equipped(CTR93_IRON_SHIELD)) {
        int si = osk_inv_find(inv, CTR93_IRON_SHIELD);
        if (si >= 0) ui_inv_activate_stack((u32)si);
    }

    ctr93.hits0 = c->npc_hits;
    ctr93.stamina0 = c->av[2];
    osk_app_test_view(3);
    OSK_LOGI("CTR93 combat start target %08lx budget %u frames sword %08lx greatsword %08lx battleaxe %08lx spell %08lx",
             (unsigned long)CTR93_TARGET, (unsigned)CTR93_MAX_FRAMES,
             (unsigned long)CTR93_IRON_SWORD, (unsigned long)CTR93_IRON_GREATSWORD,
             (unsigned long)CTR93_IRON_BATTLEAXE, (unsigned long)CTR93_SPELL_FLAMES);

    OskActorState a;
    if (osk_actors_get_loaded(CTR93_TARGET, &a) && !a.dead) {
        ctr93.target_seen = true;
        OSK_LOGI("CTR93 combat target %08lx loaded at %.1f %.1f %.1f",
                 (unsigned long)CTR93_TARGET, (double)a.pos[0], (double)a.pos[1], (double)a.pos[2]);
    } else {
        ctr93_teleport_spawn(3.14159265f);
        OSK_LOGI("CTR93 combat teleport riverwood %.1f %.1f %.1f waiting target %08lx",
                 (double)ctr93_spawn[0], (double)ctr93_spawn[1], (double)ctr93_spawn[2],
                 (unsigned long)CTR93_TARGET);
    }
}

static void ctr93_stance_input(void) {
    if (ctr93.phase_frames == 0) {
        u32 form = 0;
        OskBodyStance want = OSK_STANCE_1H;
        const char *tag = "onehand";
        if (ctr93.phase == CTR93_GREATSWORD) {
            form = CTR93_IRON_GREATSWORD, want = OSK_STANCE_GREATSWORD, tag = "greatsword";
        } else if (ctr93.phase == CTR93_BATTLEAXE) {
            form = CTR93_IRON_BATTLEAXE, want = OSK_STANCE_TWO_HANDED, tag = "battleaxe";
        } else if (ctr93.phase == CTR93_SWORD) {
            form = CTR93_IRON_SWORD, want = OSK_STANCE_1H, tag = "onehand";
        }
        if (!ctr93_equip_weapon(form, want)) {
            char msg[128];
            snprintf(msg, sizeof msg, "%s equip did not take effect", tag);
            ctr93_fail(msg);
            return;
        }
        OSK_LOGI("CTR93 combat switch to %s (%08lx) while drawn", tag, (unsigned long)form);
    }
    if ((ctr93.phase_frames % 15u) == 0) ctr93_hold_safe(0.f);
}

static void combat93_input(unsigned t, OskInput *in) {
    if (!in) return;
    if (t == 0) ctr93_begin();
    if (!ctr93.started || ctr93.failed) return;

    in->buttons = in->pressed = 0;
    in->lx = in->ly = in->rx = in->ry = 0.f;

    switch (ctr93.phase) {
    case CTR93_WAIT:
        break;
    case CTR93_DRAW: {
        OskActorState a;
        if ((ctr93.phase_frames == 0 || (ctr93.phase_frames % 12u) == 0) &&
            osk_actors_get_loaded(CTR93_TARGET, &a) && !a.dead) {
            const f32 at[3] = {a.pos[0], a.pos[1] - 80.f, a.pos[2]};
            osk_app_teleport(at, 0.f);
        }
        const OskAppCombatInfo *c = osk_app_combat_info();
        if (c && !c->weapon_drawn && c->action == OSK_BODY_ACT_NONE && (ctr93.phase_frames % 20u) == 0) {
            in->buttons |= OSK_BTN_SQUARE;
            in->pressed |= OSK_BTN_SQUARE;
        }
        break;
    }
    case CTR93_ATTACK: {
        if (ctr93.phase_frames == 0 || (ctr93.phase_frames % 8u) == 0) {
            OskActorState a;
            if (osk_actors_get_loaded(CTR93_TARGET, &a) && !a.dead) {
                const f32 at[3] = {a.pos[0], a.pos[1] - 80.f, a.pos[2]};
                osk_app_teleport(at, 0.f);
            }
        }
        const OskAppCombatInfo *c = osk_app_combat_info();
        if (c && c->action == OSK_BODY_ACT_NONE && (ctr93.phase_frames % 16u) == 0) {
            in->buttons |= OSK_BTN_R;
            in->pressed |= OSK_BTN_R;
        }
        break;
    }
    case CTR93_GREATSWORD:
    case CTR93_BATTLEAXE:
    case CTR93_SWORD:
        ctr93_stance_input();
        break;
    case CTR93_SPELL: {
        if (ctr93.phase_frames == 0) {
            u32 form = ctr93_equip_spell();
            if (!form) {
                ctr93_fail("no known concentration spell could be put into the left hand");
                break;
            }
            ctr93.spell_form = form;
            if (!app_magic_hand_spell(0) || app_magic_held(0) != form) {
                ctr93_fail("spell is not in the left hand after equip");
                break;
            }
            OskInvEquipStats es;
            OskBodyStance st = ctr93_stance(&es);
            if (es.weapon != CTR93_IRON_SWORD || es.weapon_anim != 1u || st != OSK_STANCE_1H) {
                ctr93_fail("left-hand spell changed the right-hand Iron Sword");
                break;
            }
            OSK_LOGI("CTR93 combat spell %08lx left hand, sword %08lx right",
                     (unsigned long)form, (unsigned long)es.weapon);
        }
        if ((ctr93.phase_frames % 15u) == 0) ctr93_hold_safe(0.f);
        break;
    }
    case CTR93_CAST:
        if ((ctr93.phase_frames % 15u) == 0) ctr93_hold_safe(0.f);
        in->buttons |= OSK_BTN_L;
        if (ctr93.phase_frames == 0) in->pressed |= OSK_BTN_L;
        break;
    default:
        break;
    }
}

static int ctr93_stance_check(const OskAppCombatInfo *c, u32 form, u32 anim,
                              OskBodyStance want, const char *tag, const char *capture) {
    if (c->action == OSK_BODY_ACT_EQUIP && !ctr93.swap_seen) {
        ctr93.swap_seen = true;
        ctr93.swap_frame = ctr93.phase_frames;
    }
    OskInvEquipStats es;
    OskBodyStance st = ctr93_stance(&es);
    if (es.weapon != form || es.weapon_anim != anim || st != want) {
        if (ctr93.phase_frames > 12u) {
            char msg[128];
            snprintf(msg, sizeof msg, "%s stance inactive: weapon %08lx anim %u stance %s",
                     tag, (unsigned long)es.weapon, (unsigned)es.weapon_anim, ctr93_stance_name(st));
            ctr93_fail(msg);
            return -1;
        }
        return 0;
    }
    if (!ctr93.swap_seen) {
        if (ctr93.phase_frames > 20u) {
            char msg[128];
            snprintf(msg, sizeof msg, "%s swap clip did not start", tag);
            ctr93_fail(msg);
            return -1;
        }
        return 0;
    }
    if (c->action != OSK_BODY_ACT_NONE) {
        if (ctr93.phase_frames > 80u) {
            char msg[128];
            snprintf(msg, sizeof msg, "%s swap clip did not finish (action %u)", tag, (unsigned)c->action);
            ctr93_fail(msg);
            return -1;
        }
        return 0;
    }
    if (!land_capture(capture)) {
        char msg[128];
        snprintf(msg, sizeof msg, "%s capture failed", tag);
        ctr93_fail(msg);
        return -1;
    }
    OSK_LOGI("CTR93 combat stance %s weapon %08lx anim %u exchange started %u captured %u frames",
             tag, (unsigned long)form, (unsigned)anim, ctr93.swap_frame, ctr93.phase_frames);
    return 1;
}

static int ctr93_finish(unsigned t) {
    if (!ctr93.sword_hit || !ctr93.great_ok || !ctr93.battle_ok || !ctr93.sword_ok ||
        !ctr93.spell_ok || !ctr93.cast_seen || !ctr93.cast_spent || !ctr93.cast_captured) {
        ctr93_fail("sequence ended without all replay evidence");
        OSK_LOGE("CTR93 combat FAIL %s frame %u phase %u", ctr93.reason, t, ctr93.phase);
        return -1;
    }
    OSK_LOGI("CTR93 combat PASS frames %u budget %u sword_hit 1 swing %d combat %d "
             "stances great %d battle %d onehand %d spell %08lx cast %d spent %d captures 5 "
             "magicka %.1f -> %.1f",
             t, (unsigned)CTR93_MAX_FRAMES, (int)ctr93.sword_swing, (int)ctr93.combat_seen,
             (int)ctr93.great_ok, (int)ctr93.battle_ok, (int)ctr93.sword_ok,
             (unsigned long)ctr93.spell_form, (int)ctr93.cast_seen, (int)ctr93.cast_spent,
             (double)ctr93.magicka0, (double)ctr93.magicka_low);
    return 1;
}

static int combat93_check(unsigned t, const OskAppFrame *scene) {
    if (!ctr93.started) {
        OSK_LOGE("CTR93 combat FAIL check before input frame 0");
        return -1;
    }
    if (t == 0) return 0;
    ctr93.frames = t;
    ctr93.phase_frames++;
    const OskAppCombatInfo *c = osk_app_combat_info();

    if (!scene) ctr93_fail("no app frame");
    else if (!c) ctr93_fail("no combat info");
    else if (c->dead) ctr93_fail("player died");
    if (ctr93.failed) {
        OSK_LOGE("CTR93 combat FAIL %s frame %u phase %u", ctr93.reason, t, ctr93.phase);
        return -1;
    }
    if (scene->transition != OSK_APP_TRANSITION_NONE) {
        if (t >= CTR93_MAX_FRAMES) {
            ctr93_fail("frame budget exhausted during transition");
            OSK_LOGE("CTR93 combat FAIL %s frame %u phase %u", ctr93.reason, t, ctr93.phase);
            return -1;
        }
        return 0;
    }

    switch (ctr93.phase) {
    case CTR93_WAIT: {
        OskActorState a;
        if (osk_actors_get_loaded(CTR93_TARGET, &a) && !a.dead) {
            if (!ctr93.target_seen)
                OSK_LOGI("CTR93 combat target %08lx loaded at %.1f %.1f %.1f frame %u",
                         (unsigned long)CTR93_TARGET, (double)a.pos[0], (double)a.pos[1],
                         (double)a.pos[2], t);
            ctr93.target_seen = true;
            ctr93_enter(CTR93_DRAW);
        } else if (ctr93.phase_frames > 120u) {
            ctr93_fail("target 00013482 did not load");
        }
        break;
    }
    case CTR93_DRAW: {
        OskInvEquipStats es;
        OskBodyStance st = ctr93_stance(&es);
        if (c->weapon_drawn && c->action == OSK_BODY_ACT_NONE) {
            if (es.weapon != CTR93_IRON_SWORD || es.weapon_anim != 1u || st != OSK_STANCE_1H) {
                ctr93_fail("Iron Sword is not drawn in the one-handed stance");
                break;
            }
            ctr93.hits0 = c->npc_hits;
            ctr93.stamina0 = c->av[2];
            OSK_LOGI("CTR93 combat sword drawn weapon %08lx anim %u stance %s shield %08lx stamina %.1f frame %u",
                     (unsigned long)es.weapon, (unsigned)es.weapon_anim, ctr93_stance_name(st),
                     (unsigned long)es.shield, (double)c->av[2], t);
            ctr93_enter(CTR93_ATTACK);
        } else if (ctr93.phase_frames > 70u) {
            ctr93_fail("Iron Sword draw timed out");
        }
        break;
    }
    case CTR93_ATTACK: {
        if (c->in_combat) ctr93.combat_seen = true;
        if ((c->action == OSK_BODY_ACT_ATTACK_R || c->action == OSK_BODY_ACT_ATTACK_L ||
             c->action == OSK_BODY_ACT_POWER) && !ctr93.sword_swing) {
            ctr93.sword_swing = true;
            OSK_LOGI("CTR93 combat sword swing action %u stance %s frame %u",
                     (unsigned)c->action, ctr93_stance_name(ctr93_stance(NULL)), t);
        }
        if (c->npc_hits > ctr93.hits0) {
            if (!ctr93.sword_hit) {
                ctr93.sword_hit = true;
                OSK_LOGI("CTR93 combat sword hit target %08lx action %u hits %lu damage %.1f "
                         "taken %lu stamina %.1f -> %.1f frame %u",
                         (unsigned long)CTR93_TARGET, (unsigned)c->action,
                         (unsigned long)c->npc_hits, (double)c->last_blow,
                         (unsigned long)c->hits_taken, (double)ctr93.stamina0,
                         (double)c->av[2], t);
            }
            if (!ctr93.sword_captured) {
                if (!land_capture("sdmc:/sword93.bgr")) {
                    ctr93_fail("sword hit capture failed");
                    break;
                }
                ctr93.sword_captured = true;
            }
            if (ctr93.sword_swing && ctr93.sword_hit && ctr93.sword_captured) {
                ctr93_hold_safe(0.f);
                ctr93_enter(CTR93_GREATSWORD);
            }
        } else if (ctr93.phase_frames > 90u) {
            ctr93_fail("sword did not land a hit on target 00013482");
        }
        break;
    }
    case CTR93_GREATSWORD: {
        int r = ctr93_stance_check(c, CTR93_IRON_GREATSWORD, 5u, OSK_STANCE_GREATSWORD,
                                   "greatsword", "sdmc:/great93.bgr");
        if (r < 0) break;
        if (r > 0) { ctr93.great_ok = true; ctr93_enter(CTR93_BATTLEAXE); }
        break;
    }
    case CTR93_BATTLEAXE: {
        int r = ctr93_stance_check(c, CTR93_IRON_BATTLEAXE, 6u, OSK_STANCE_TWO_HANDED,
                                   "battleaxe", "sdmc:/battle93.bgr");
        if (r < 0) break;
        if (r > 0) { ctr93.battle_ok = true; ctr93_enter(CTR93_SWORD); }
        break;
    }
    case CTR93_SWORD: {
        int r = ctr93_stance_check(c, CTR93_IRON_SWORD, 1u, OSK_STANCE_1H,
                                   "onehand", "sdmc:/onehand93.bgr");
        if (r < 0) break;
        if (r > 0) { ctr93.sword_ok = true; ctr93_enter(CTR93_SPELL); }
        break;
    }
    case CTR93_SPELL: {
        if (c->action == OSK_BODY_ACT_EQUIP && !ctr93.swap_seen) {
            ctr93.swap_seen = true;
            ctr93.swap_frame = ctr93.phase_frames;
        }
        OskInvEquipStats es;
        OskBodyStance st = ctr93_stance(&es);
        const bool held = app_magic_hand_spell(0) && app_magic_held(0) == ctr93.spell_form;
        if (!held || es.weapon != CTR93_IRON_SWORD || es.weapon_anim != 1u || st != OSK_STANCE_1H) {
            if (ctr93.phase_frames > 15u) ctr93_fail("spell and sword are not ready in their hands");
            break;
        }
        if (!ctr93.swap_seen) {
            if (ctr93.phase_frames > 20u) ctr93_fail("spell hand swap clip did not start");
            break;
        }
        if (c->action != OSK_BODY_ACT_NONE) {
            if (ctr93.phase_frames > 80u) ctr93_fail("spell hand swap clip did not finish");
            break;
        }
        ctr93.spell_ok = true;
        ctr93.magicka0 = c->av[1];
        ctr93.magicka_low = c->av[1];
        OSK_LOGI("CTR93 combat spell %08lx left hand ready, sword %08lx right; exchange %u frames %u magicka %.1f",
                 (unsigned long)ctr93.spell_form, (unsigned long)es.weapon,
                 ctr93.swap_frame, ctr93.phase_frames, (double)c->av[1]);
        ctr93_enter(CTR93_CAST);
        break;
    }
    case CTR93_CAST: {
        if (c->av[1] < ctr93.magicka_low) ctr93.magicka_low = c->av[1];
        const int casting = app_magic_casting();
        const u32 stream = app_magic_streams();
        if (casting > 0) {
            ctr93.cast_seen = true;
            ctr93.cast_frames++;
        }
        if (ctr93.magicka0 - ctr93.magicka_low > 0.05f) ctr93.cast_spent = true;
        if (!ctr93.cast_captured && ctr93.cast_seen && ctr93.cast_frames >= 6u && ctr93.cast_spent) {
            if (!land_capture("sdmc:/cast93.bgr")) {
                ctr93_fail("cast capture failed");
                break;
            }
            ctr93.cast_captured = true;
            OSK_LOGI("CTR93 combat cast spell %08lx casting %d stream %08lx magicka %.1f -> %.1f frame %u",
                     (unsigned long)ctr93.spell_form, casting, (unsigned long)stream,
                     (double)ctr93.magicka0, (double)ctr93.magicka_low, t);
        }
        if (ctr93.cast_captured) return ctr93_finish(t);
        if (ctr93.phase_frames > 70u) ctr93_fail("Flames cast did not show casting and magicka use");
        break;
    }
    default:
        ctr93_fail("invalid phase");
        break;
    }

    if (ctr93.failed) {
        OSK_LOGE("CTR93 combat FAIL %s frame %u phase %u", ctr93.reason, t, ctr93.phase);
        return -1;
    }
    if (t >= CTR93_MAX_FRAMES) {
        ctr93_fail("frame budget 295 exhausted");
        OSK_LOGE("CTR93 combat FAIL %s frame %u phase %u", ctr93.reason, t, ctr93.phase);
        return -1;
    }
    return 0;
}

#endif
