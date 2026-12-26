#include "inventory/inventory.h"

// Test 56: inside Bleak Falls Barrow (0x371DE), straight after puzzle.h's pillar puzzle. dungeon.h's
// dungeon() is meant to call arvel() between puzzle() and the travel back out, and main.c to include this
// header after puzzle.h. Plays the spider encounter and Arvel the way tests/test_bleak_falls_live.cpp's
// web() and arvel() do, with the real refs of build/ctr45/interiors_refs.csv (cell 0x371DE): the
// destructible corridor web 0xAA83F bars the way until the sword cuts it, the Wounded Frostbite Spider
// 0x3A1E1 drops off its ceiling ambush when the trigger box at (2340,-3000) is stepped into, and further
// in Arvel the Swift 0x39655 hangs in his web 0x1FC43 at (3918,-3314). When that milestone holds, free him
// (MS13 -> 35), wait for the draugr to have him or finish him with the sword, and loot the Golden Claw
// 0x39647 off his body (MS13 -> 40). Uses town.h's step/step_input/idle/scene and puzzle.h's
// puzzle_mid/puzzle_prop/puzzle_aim/puzzle_look/puzzle_wrap. No quest stage is forced and there is no
// console here: only teleports, stick aim and SQUARE/R, and every stage is only read. The return is the
// milestone (the web, the spider encounter, Arvel trapped with his real refs); the free/claw outcome is
// logged on the "CTR91 arvel free" line and stays out of the return until the stage flow is proven on
// this fixture.
enum { ARVEL_BARROW=0x371DE, ARVEL_WEB=0xAA83F, ARVEL_SPIDER=0x3A1E1,
       ARVEL_KIT=0x1FC43, ARVEL_NPC=0x39655, ARVEL_CLAW=0x39647 };

/* MS13's stage, as the upstream test's stage(). -1 without the quest system. */
static int arvel_stage(void) {
    OskQuestSys *q=osk_quest_app_sys();
    return q?osk_quest_get_stage(q,CLAW_QUEST):-1;
}

/* The upstream test's walk(): the left stick towards (x,y), true once within `near`. */
static bool arvel_walk(float x, float y, int max, float near) {
    for (int i=0;i<max;i++) {
        float dx=x-scene->player_pos[0], dy=y-scene->player_pos[1];
        if (hypotf(dx,dy)<near) return true;
        float yaw,pitch;
        puzzle_look(&yaw,&pitch);
        (void)pitch;
        float e=puzzle_wrap(atan2f(dx,dy)-yaw);
        OskInput in={0};
        in.rx=fabsf(e)>0.02f?fmaxf(-1.f,fminf(1.f,e*6.f)):0.f;
        in.ly=fabsf(e)<0.5f?1.f:0.f;
        if (!step_input(in)) return false;
    }
    return false;
}

/* The upstream test's fight(): in blade reach, aim at the body, R; walks after it when it gets away, and
   closes the distance with a teleport when walking does not (town.h's fight() does the same). True when
   the ref is dead; the player's own death ends it (no console here to heal). */
static bool arvel_fight(u32 ref, int max) {
    OskQuestSys *q=osk_quest_app_sys();
    for (int i=0;i<max;i++) {
        if (q && osk_quest_ref_dead(q,ref)) return true;
        OskActorState a;
        memset(&a,0,sizeof a);
        if (!osk_actors_get(ref,&a)) { if (!idle(10)) return false; continue; }
        if (a.dead) return true;
        const OskAppCombatInfo *c=osk_app_combat_info();
        if (c && c->dead) {
            OSK_LOGI("CTR91 arvel fight %08lx: the player died",(unsigned long)ref);
            return false;
        }
        /* a big body (the spider, radius 109) keeps the player further off than a man's: the blade still reaches */
        float reach=170.f+(a.cap_radius>40.f?a.cap_radius-40.f:0.f);
        if (hypotf(a.pos[0]-scene->player_pos[0],a.pos[1]-scene->player_pos[1])>reach) {
            if (!arvel_walk(a.pos[0],a.pos[1],20,reach-10.f)) {
                osk_app_teleport((float[]){a.pos[0],a.pos[1]-80.f,a.pos[2]},0.f);
                if (!idle(4)) return false;
            }
            continue;
        }
        float t[3]={a.pos[0],a.pos[1],a.pos[2]+40.f};
        puzzle_aim(t,30);
        if (!step(OSK_BTN_R,0) || !idle(30)) return false;
    }
    OskActorState a;
    memset(&a,0,sizeof a);
    if (q && osk_quest_ref_dead(q,ref)) return true;
    return osk_actors_get(ref,&a) && a.dead;
}

/* The upstream test's search() take-all through the inventory API, as town.h's fight() loots: every stack
   of the corpse into the pack, each transfer reported as the transfer screen reports it (the quests' AIPL
   event), then the corpse touched. */
static bool arvel_loot(u32 ref, u32 base) {
    OskInventory *body=osk_loot_open(ref,base,OSK_CONT_KIND_CORPSE);
    if (!body) {
        OSK_LOGI("CTR91 arvel loot %08lx: no corpse inventory",(unsigned long)ref);
        return false;
    }
    unsigned long took=0;
    while (body->n) {
        OskInvStack s=body->s[body->n-1];
        s32 n=osk_inv_transfer(body,(u32)(body->n-1),s.count,osk_inv_player(),0);
        if (n<=0) break;
        osk_app_item_acquired(s.form,n,ref,0);
        took+=(unsigned long)n;
    }
    osk_loot_touch(ref);
    OSK_LOGI("CTR91 arvel loot %08lx took %lu, %u stacks left",(unsigned long)ref,took,(unsigned)body->n);
    return took>0;
}

static bool arvel(void) {
    /* Inside the barrow, straight after puzzle(). */
    if (!scene || !scene->interior || scene->location_form!=ARVEL_BARROW) {
        OSK_LOGI("CTR91 arvel FAIL not inside %08lx (interior %u loc %08lx)",
                 (unsigned long)ARVEL_BARROW,scene?(unsigned)scene->interior:0,
                 scene?(unsigned long)scene->location_form:0ul);
        return false;
    }
    if (!idle(30)) return false;
    const OskAppCombatInfo *ci=osk_app_combat_info();
    if (ci && ci->dead) {
        OSK_LOGI("CTR91 arvel FAIL the player is dead at entry");
        return false;
    }
    OskQuestSys *q=osk_quest_app_sys();
    bool ok=true;
    int stage0=arvel_stage();

    /* ---- the corridor web and the spider (the upstream test's web()) ---- */
    float web[3]={0,0,0};
    OskWorldPropState wp;
    bool web_placed=puzzle_mid(ARVEL_WEB,web);
    bool web_had=puzzle_prop(ARVEL_WEB,&wp);
    OSK_LOGI("CTR91 arvel web %08lx placed %d at %.1f %.1f %.1f, prop %d anim %s moved %u; MS13 %d",
             (unsigned long)ARVEL_WEB,(int)web_placed,(double)web[0],(double)web[1],(double)web[2],
             (int)web_had,(web_had&&wp.anim&&wp.anim[0])?wp.anim:"(none)",(unsigned)wp.moved,stage0);
    if (!web_placed) ok=false;

    /* It bars the way: the stick alone does not get past it. */
    osk_app_teleport((float[]){2302.f,-2680.f,-1770.f},0.f);
    if (!idle(20)) return false;
    bool reached=arvel_walk(2340.f,-3000.f,120,30.f);
    float away=hypotf(2340.f-scene->player_pos[0],-3000.f-scene->player_pos[1]);
    bool barred=!reached && away>100.f;
    OSK_LOGI("CTR91 arvel web barred %d (reached %d, %.0f short of the far side)",
             (int)barred,(int)reached,(double)away);
    if (!barred) ok=false;

    /* Cut it with the sword, as upstream: draw, aim at the web, R four times. */
    osk_app_teleport((float[]){2302.f,-2680.f,-1770.f},0.f);
    if (!idle(20)) return false;
    ci=osk_app_combat_info();
    if (ci && !ci->weapon_drawn && (!step(OSK_BTN_SQUARE,0) || !idle(36))) return false;
    const float at_web[3]={2302.f,-2775.f,-1727.f}; /* the upstream aim point, 56 above the ref's origin */
    for (int i=0;i<4;i++) {
        puzzle_aim(at_web,40);
        if (!idle(3)) return false;
        const OskAppItemInfo *ii=osk_app_item_info();
        OSK_LOGI("CTR91 arvel web swing %d: crosshair %08lx prompt %d",i+1,
                 ii?(unsigned long)ii->target_ref:0ul,ii?(int)ii->prompt[0]:0);
        if (!step(OSK_BTN_R,0) || !idle(45)) return false;
    }
    bool through=arvel_walk(2340.f,-3000.f,300,30.f);
    bool web_now=puzzle_prop(ARVEL_WEB,&wp);
    OSK_LOGI("CTR91 arvel web cut: through %d, prop %d anim %s moved %u; MS13 %d",
             (int)through,(int)web_now,(web_now&&wp.anim&&wp.anim[0])?wp.anim:"(none)",
             (unsigned)wp.moved,arvel_stage());
    if (!through) ok=false;

    /* The ambush: stepping into the trigger box drops the spider off its ceiling perch
       (tests/ingame_dungeon.cpp fights() waits for z to cross -1700). */
    if (!idle(60)) return false;
    OskActorState sp;
    memset(&sp,0,sizeof sp);
    bool seen=osk_actors_get(ARVEL_SPIDER,&sp);
    float was[3]={0,0,0};
    if (seen) memcpy(was,sp.pos,sizeof was);
    bool dropped=false,engaged=false;
    for (int i=0;i<360;i++) {
        if (!seen) {
            if (!idle(1)) return false;
            seen=osk_actors_get(ARVEL_SPIDER,&sp);
            if (seen) memcpy(was,sp.pos,sizeof was);
            continue;
        }
        if (was[2]>-1700.f && sp.pos[2]<-1700.f) dropped=true;
        if (dropped || sp.combat>=3 || hypotf(sp.pos[0]-was[0],sp.pos[1]-was[1])>120.f) { engaged=true; break; }
        if (!idle(1)) return false;
        seen=osk_actors_get(ARVEL_SPIDER,&sp);
    }
    OSK_LOGI("CTR91 arvel spider %08lx seen %d loaded %u z %.1f -> %.1f dropped %d combat %u engaged %d",
             (unsigned long)ARVEL_SPIDER,(int)seen,seen?(unsigned)sp.loaded:0,
             (double)was[2],seen?(double)sp.pos[2]:0.0,(int)dropped,seen?(unsigned)sp.combat:0,(int)engaged);
    if (!seen || !engaged) ok=false;

    bool spider_dead=seen?arvel_fight(ARVEL_SPIDER,120):false;
    if (!idle(60)) return false;
    OSK_LOGI("CTR91 arvel spider dead %d; MS13 %d -> %d",(int)spider_dead,stage0,arvel_stage());

    /* ---- Arvel in his web (the upstream test's arvel()) ---- */
    osk_app_teleport((float[]){3780.f,-3310.f,-1777.f},0.f);
    if (!idle(90)) return false;
    ci=osk_app_combat_info();
    if (ci && !ci->weapon_drawn && (!step(OSK_BTN_SQUARE,0) || !idle(36))) return false;
    float kit[3]={0,0,0};
    bool kit_placed=puzzle_mid(ARVEL_KIT,kit);
    OskActorState ar;
    memset(&ar,0,sizeof ar);
    bool arvel_seen=osk_actors_get(ARVEL_NPC,&ar);
    bool trapped=arvel_seen && hypotf(ar.pos[0]-3918.f,ar.pos[1]+3314.f)<60.f;
    OSK_LOGI("CTR91 arvel npc %08lx seen %d loaded %u at %.1f %.1f %.1f trapped %d; his web %08lx placed %d at %.1f %.1f %.1f; MS13 %d",
             (unsigned long)ARVEL_NPC,(int)arvel_seen,arvel_seen?(unsigned)ar.loaded:0,
             arvel_seen?(double)ar.pos[0]:0.0,arvel_seen?(double)ar.pos[1]:0.0,arvel_seen?(double)ar.pos[2]:0.0,
             (int)trapped,(unsigned long)ARVEL_KIT,(int)kit_placed,
             (double)kit[0],(double)kit[1],(double)kit[2],arvel_stage());
    if (!trapped || !kit_placed) ok=false;

    /* Free him when he is trapped: cut his web until MS13 reaches 35, as upstream. */
    bool freed=false,ran=false,dead=false,claw=false;
    if (trapped) {
        int stage_cut=arvel_stage();
        const float at_kit[3]={3918.f,-3314.f,-1700.f}; /* the upstream aim point */
        for (int i=0;i<6 && stage_cut<35;i++) {
            puzzle_aim(at_kit,90);
            if (!step(OSK_BTN_R,0) || !idle(60)) return false;
            stage_cut=arvel_stage();
            OSK_LOGI("CTR91 arvel cut %d: MS13 %d",i+1,stage_cut);
        }
        freed=stage_cut>=35;
        /* off he runs */
        for (int i=0;i<1500 && !ran;i++) {
            if (!idle(1)) return false;
            if (osk_actors_get(ARVEL_NPC,&ar)) {
                arvel_seen=true;
                if (hypotf(ar.pos[0]-3918.f,ar.pos[1]+3314.f)>400.f) ran=true;
            }
            ci=osk_app_combat_info();
            if (ci && ci->dead) break;
        }
        /* the draugr have him, or the sword */
        for (int i=0;i<80 && !dead;i++) {
            if (q && osk_quest_ref_dead(q,ARVEL_NPC)) { dead=true; break; }
            if (!idle(30)) return false;
            ci=osk_app_combat_info();
            if (ci && ci->dead) { OSK_LOGI("CTR91 arvel: the player died waiting for Arvel"); break; }
            if (osk_actors_get(ARVEL_NPC,&ar)) {
                arvel_seen=true;
                if (ar.dead) { dead=true; break; }
                if (hypotf(ar.pos[0]-scene->player_pos[0],ar.pos[1]-scene->player_pos[1])>1500.f)
                    arvel_walk(ar.pos[0],ar.pos[1],60,600.f);
            }
        }
        if (!dead && arvel_seen) dead=arvel_fight(ARVEL_NPC,200);
        if (dead) {
            if (!idle(240)) return false;
            if (osk_actors_get(ARVEL_NPC,&ar)) {
                arvel_loot(ARVEL_NPC,ar.npc_id);
                claw=osk_inv_count(osk_inv_player(),ARVEL_CLAW)==1;
            }
        }
    }
    OSK_LOGI("CTR91 arvel free %d ran %d dead %d claw %d; MS13 %d -> %d",
             (int)freed,(int)ran,(int)dead,(int)claw,stage0,arvel_stage());
    OSK_LOGI("CTR91 arvel %s",ok?"OK":"FAIL");
    return ok;
}
