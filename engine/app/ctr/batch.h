#include "game/crime.h"
#include "game/perks.h"
#include "game/physics.h"
#include "game/skills.h"
#include "ui/ui_swf_craft.h"

int ctr_forge(void),ctr_brew(void),ctr_enchant(void),ctr_pick(void);
static int levels(void) {
    const OskPlayerSkills *s=osk_app_player_skills();
    if (!s) return 0;
    unsigned level=s->level,points=s->perk_points;
    float hp=osk_app_combat_info()->av_max[0];
    int k=OSK_AV_SMITHING-OSK_AV_FIRST_SKILL;
    float smith=s->base[k];
    if (!osk_app_train(k) || s->base[k]<=smith) return 0;
    // Accelerated XP fixture, not a forced level or perk.
    for (int i=0;i<20 && !osk_skills_level_waiting(s);i++)
        osk_app_crafted(OSK_AV_SMITHING,250,0,0);
    if (!osk_app_level_up(0) || s->level!=level+1 || s->perk_points!=points+1 ||
        osk_app_combat_info()->av_max[0]!=hp+10) return 0;
    return osk_app_take_perk(OSK_PERK_ARMSMAN_1) && osk_app_has_perk(OSK_PERK_ARMSMAN_1) &&
           s->perk_points==points && !osk_app_take_perk(OSK_PERK_ARMSMAN_1);
}
static int companion(void) {
    u32 ref=0x1348c;
    OskActorState a;
    if (!osk_actors_get_loaded(ref,&a) || !osk_actors_follower_cmd(ref,OSK_FOLLOW_CMD_FOLLOW)) return 0;
    OskFollowerItem sword={.form_id=0x12eb7,.kind=OSK_FITEM_WEAPON,.rating=7,.weight=9};
    int ok=osk_actors_follower_state(ref)==OSK_FOLLOW_CMD_FOLLOW &&
           osk_actors_follower_give_item(ref,&sword) && osk_actors_follower_equipped_weapon(ref)==sword.form_id &&
           osk_actors_follower_remove_item(ref,sword.weight,sword.form_id) &&
           osk_actors_follower_cmd(ref,OSK_FOLLOW_CMD_WAIT) && osk_actors_follower_state(ref)==OSK_FOLLOW_CMD_WAIT;
    return osk_actors_follower_cmd(ref,OSK_FOLLOW_CMD_DISMISS) && !osk_actors_follower_state(ref) && ok;
}
static int guards(void) {
    OskCrimeSys c;
    osk_crime_init(&c);
    OskHold h=OSK_HOLD_WHITERUN;
    u32 paid=0,days=0;
    int confiscate=0;
    float loss=0;
    // Theft takes the value of the goods; the default fine is half of it.
    osk_crime_report(&c,h,OSK_CRIME_THEFT,100,0);
    return osk_crime_guard_check(&c,h)==OSK_GUARD_IGNORE &&
           osk_crime_report(&c,h,OSK_CRIME_THEFT,100,LUCAN)>=0 &&
           osk_crime_guard_check(&c,h)==OSK_GUARD_ARREST &&
           !osk_crime_pay_fine(&c,h,49,&paid,&confiscate) &&
           osk_crime_pay_fine(&c,h,50,&paid,&confiscate) && paid==50 && confiscate &&
           osk_crime_guard_check(&c,h)==OSK_GUARD_IGNORE &&
           osk_crime_report(&c,h,OSK_CRIME_ASSAULT,200,LUCAN)>=0 &&
           osk_crime_go_to_jail(&c,h,&days,&loss) && days>0 && osk_crime_guard_check(&c,h)==OSK_GUARD_IGNORE;
}
static void trip(void *u,u32 ref,u8 kind,u32 victim,const float p[3],float speed,float dmg,float stagger) {
    if (ref==0xff000043 && kind==OSK_TRAP_TRIPWIRE && victim==0 && dmg==15) ++*(unsigned *)u;
}
static int physics(void) {
    const float *p=scene->player_pos;
    float m[12]={1,0,0,p[0],0,1,0,p[1],0,0,1,p[2]+100};
    u32 ball=osk_phys_add_sphere(8,3,m,0xff000044);
    if (!ball) return 0;
    OskTrapDef t={.ref_id=0xff000043,.kind=OSK_TRAP_TRIPWIRE,.armed=1,.one_shot=1,
                  .half_extents={20,20,20},.damage=15,.cooldown=.1f};
    OskPhysChar ch={.radius=15,.height=100,.vel={50,0,0}};
    unsigned hits=0;
    osk_phys_set_trap_fn(trip,&hits);
    u32 trap=osk_phys_add_trap(&t);
    for (int i=0;i<60;i++) osk_phys_step(osk_app_collision(),1.f/30,&ch,1);
    int valid=osk_phys_matrix(ball,m);
    osk_phys_set_trap_fn(NULL,NULL);
    osk_phys_remove_trap(trap);
    osk_phys_remove(ball);
    OSK_LOGI("CTR91 physics defs %lu sphere z %.1f -> %.1f floor %.1f trap %u",
             (unsigned long)osk_phys_def_count(),p[2]+100,m[11],p[2],hits);
    return valid && osk_phys_def_count() && hits==1 && fabsf(m[11]-p[2])<30;
}
static int archery(void) {
    const u32 bow=0x3b562,arrow=0x1397d;
    OskInventory *p=osk_inv_player();
    if (!osk_inv_add(p,bow,1,0) || !osk_inv_add(p,arrow,5,0)) return 0;
    // The inventory action also notifies the quest and spell-hand hooks.
    ui_inv_activate_stack(osk_inv_find(p,bow));
    if (!osk_inv_is_equipped(arrow)) ui_inv_activate_stack(osk_inv_find(p,arrow));
    if (!idle(10)) return 0;
    if (!osk_app_combat_info()->weapon_drawn && !step(OSK_BTN_SQUARE,0)) return 0;
    for (unsigned i=0;i<100;i++) {
        const OskAppCombatInfo *c=osk_app_combat_info();
        if (c->weapon_drawn && c->action==OSK_BODY_ACT_NONE) break;
        if (!step(0,0)) return 0;
    }
    OskInvEquipStats es;
    osk_inv_equip_stats(&es);
    OSK_LOGI("CTR91 bow weapon %08lx anim %lu ammo %08lx drawn %lu",(unsigned long)es.weapon,
             (unsigned long)es.weapon_anim,(unsigned long)es.ammo,(unsigned long)osk_app_combat_info()->weapon_drawn);
    if (es.weapon!=bow || es.ammo!=arrow || !osk_app_combat_info()->weapon_drawn) return 0;
    int n=osk_inv_count(p,arrow),draw=0,loose=0;
    for (int i=0;i<95;i++) {
        if (!step(i?0:OSK_BTN_R,i<60?OSK_BTN_R:0)) return 0;
        int act=osk_app_combat_info()->action;
        draw|=act==OSK_BODY_ACT_BOW_DRAW;
        loose|=act==OSK_BODY_ACT_BOW_LOOSE;
    }
    OSK_LOGI("CTR91 bow draw %d loose %d arrows %d -> %d",draw,loose,n,(int)osk_inv_count(p,arrow));
    return draw && loose && osk_inv_count(p,arrow)==n-1;
}
static bool batch(void) {
    if (!settle(0) || !idle(45)) return false;
    const OskUiContext ctx={.skills=osk_app_player_skills(),.quests=osk_quest_app_sys(),
        .crafted=osk_app_crafted,.has_perk=osk_app_has_perk,.get_av=osk_app_player_get_av};
    const OskUiContext *prev=ui_swf.ctx;
    Craft saved=craft;
    ui_swf.ctx=&ctx;
    static const struct { const char *name; int (*run)(void); } cases[]={
        {"forge",ctr_forge},{"alchemy",ctr_brew},{"enchant",ctr_enchant},{"lock",ctr_pick},
        {"level-perk",levels},{"follower",companion},{"crime-jail",guards},{"physics-trap",physics}
    };
    bool ok=true;
    for (unsigned i=0;i<sizeof cases/sizeof cases[0];i++) {
        char line[80];
        int result=cases[i].run();
        snprintf(line,sizeof line,"check %s %s",cases[i].name,result?"OK":"failed");
        report(line);
        ok&=result!=0;
    }
    ui_swf.ctx=prev;
    craft=saved;
    int shot=archery();
    report(shot?"check archery OK":"check archery failed");
    return ok && shot;
}
