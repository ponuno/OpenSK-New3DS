#include "game/player_body.h"

/* CTR91: shield combat against Alvor (0x13482, the fight() target). Lands a blow to engage him, raises the
 * shield with OSK_BTN_L held, waits for OSK_BODY_ACT_BLOCK and for his answer (OSK_BODY_ACT_BLOCK_HIT or a
 * rise in hits_taken), then drops the guard and counterattacks with OSK_BTN_R. Bounded at 600 steps. Runs on
 * the live session outside the save/load snapshot, using the same step() inputs as town.h. */
static bool battle(void) {
    const u32 ref=0x13482;
    OskActorState a;
    if (!osk_actors_get_loaded(ref,&a) || a.dead) return false;
    const OskAppCombatInfo before=*osk_app_combat_info();
    if (!before.weapon_drawn && (!step(OSK_BTN_SQUARE,0) || !idle(36))) return false;

    bool hit_him=false,blocking=false,block_hit=false,countered=false;
    float low=before.av[0];
    u32 taken0=before.hits_taken,dealt0=before.npc_hits;

    for (int i=0;i<600;i++) {
        if (!osk_actors_get_loaded(ref,&a)) return false;
        if (a.dead) break;
        if (i%10==0) osk_app_teleport((float[]){a.pos[0],a.pos[1]-80,a.pos[2]},0);

        unsigned pressed=0,held=0;
        const OskAppCombatInfo *c=osk_app_combat_info();

        if (!hit_him) {
            if (i%30==0) pressed=OSK_BTN_R;
        } else if (!blocking) {
            held=OSK_BTN_L;                  /* shield up, held */
            if (c->action==OSK_BODY_ACT_BLOCK) blocking=true;
        } else if (!block_hit) {
            held=OSK_BTN_L;                  /* keep the guard; wait for his blow */
            if (c->action==OSK_BODY_ACT_BLOCK_HIT) block_hit=true;
        } else if (!countered) {
            if (c->action==OSK_BODY_ACT_NONE && i%10==0) pressed=OSK_BTN_R;
        }

        if (!step(pressed,held)) return false;

        c=osk_app_combat_info();
        low=fminf(low,c->av[0]);
        if (c->action==OSK_BODY_ACT_BLOCK) blocking=true;
        if (c->action==OSK_BODY_ACT_BLOCK_HIT) block_hit=true;
        if (c->npc_hits>dealt0) hit_him=true;
        if (block_hit && c->npc_hits>dealt0+1) { countered=true; break; }

        if (i%60==29 || c->dead)
            OSK_LOGI("CTR91 battle %d hit %d block %d blockhit %d counter %d hp %.1f AI %u",
                     i,hit_him,blocking,block_hit,countered,low,(unsigned)a.combat);
        if (c->dead) break;
    }

    const OskAppCombatInfo c=*osk_app_combat_info();
    OSK_LOGI("CTR91 battle %08lx hit %d block %d blockhit %d counter %d dealt %lu taken %lu hp %.1f -> %.1f dead %u",
             (unsigned long)ref,hit_him,blocking,block_hit,countered,
             (unsigned long)c.npc_hits,(unsigned long)c.hits_taken,before.av[0],low,(unsigned)a.dead);

    return hit_him && blocking && block_hit && countered &&
           c.npc_hits>dealt0+1 && c.hits_taken>taken0 && !c.dead;
}
