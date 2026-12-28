#pragma once
#include "app/app_skills.h"
#include "game/perks.h"

/* Isolated Riverwood run. Only XP is accelerated; menu84 owns both spends. */
static bool skills95_probe_tap(int x,int y,int settle) {
    for (int i=0;i<=settle;i++) {
        if (tab83!=SKILLS83 || osk_ui_screen()!=OSK_UI_SKILLS) return false;
        touchPosition p={.px=x,.py=y};
        u32 held=i?0:KEY_TOUCH,down=held;
        if (osk_ui_box_active()) {
            if (!skills95_question()) return false;
            if (!i) down|=skills95_answer(p);
        } else skills95_pad(p,&held,&down);
        if (down&KEY_ZL) return false;
        menu84(held,down,NULL);
        pace_30();
    }
    return tab83==SKILLS83 && osk_ui_screen()==OSK_UI_SKILLS && ui_swf.p &&
           ui_swf.menu==&swf_menu_skills;
}

static bool skills95_probe_shot(const char *stage) {
    char path[64];
    snprintf(path,sizeof path,"sdmc:/skills95-%s.bgr",stage);
    if (!land_capture(path)) return false;
    snprintf(path,sizeof path,"sdmc:/skills95-%s.raw",stage);
    FILE *fp=fopen(path,"wb");
    if (!fp) return false;
    size_t written=fwrite(page83,1,sizeof page83,fp);
    return fclose(fp)==0 && written==sizeof page83;
}

static bool skills95_probe(void) {
    const char *phase="fixture";
    OskPlayerSkills *s=app_skills();
    if (!s || tab83 || osk_ui_active() || osk_ui_box_active() ||
        osk_app_has_perk(OSK_PERK_ARMSMAN_1)) goto fail;
    unsigned level=s->level,points=s->perk_points;
    OskAppCombatInfo before=*osk_app_combat_info();
    for (int i=0;i<60 && !osk_skills_level_waiting(s);i++)
        osk_skills_increment(s,OSK_AV_SMITHING-OSK_AV_FIRST_SKILL,1);
    if (!osk_skills_level_waiting(s)) goto fail;

    phase="statsmenu";
    tab83=SKILLS83;
    osk_app_pause(1);
    for (int i=0;i<180 && tab83==SKILLS83;i++) {
        /* First visit can queue tutorial boxes before the attribute picker. */
        if (skills95_question()) goto fail;
        u32 key=osk_ui_box_active()?KEY_A:0;
        menu84(key,key,NULL);
        pace_30();
        if (!key && !osk_ui_box_active() && loaded_frames84>=20 && ui_swf.p &&
            ui_swf.menu==&swf_menu_skills && skills95_wait()) break;
    }
    if (!ui_swf.p || ui_swf.menu!=&swf_menu_skills || loaded_frames84<20 ||
        osk_ui_box_active() || !skills95_wait()) goto fail;

    phase="focus stamina";
    if (!skills95_probe_tap(260,120,2) || skills95_column!=2 || !skills95_wait() ||
        s->level!=level || s->perk_points!=points || !skills95_probe_shot("level")) goto fail;
    phase="raise stamina";
    if (!skills95_probe_tap(245,216,4) || osk_skills_level_waiting(s) ||
        s->level!=level+1 || s->perk_points!=points+1) goto fail;
    for (int i=0;i<3;i++)
        if (osk_app_combat_info()->av_max[i]!=before.av_max[i]+(i==2?10:0)) goto fail;

    phase="skill names";
    if (!skills95_ring_valid()) goto fail;
    OSK_LOGI("CTR95 skills ring 18 names verified");
    phase="Armsman";
    for (int i=0;i<18 && skills95_view().skill!=0;i++)
        if (!skills95_probe_tap(298,44,2)) goto fail;
    if (skills95_view().skill!=0 || !skills95_probe_tap(154,216,30)) goto fail;
    Skills95 v=skills95_view();
    if (v.form!=OSK_PERK_ARMSMAN_1 || v.owned || !v.open ||
        !skills95_probe_shot("perk")) goto fail;
    phase="cancel";
    if (!skills95_probe_tap(154,216,2) || !skills95_question() ||
        !skills95_probe_shot("confirm") || !skills95_probe_tap(70,216,2) ||
        osk_ui_box_active() || osk_app_has_perk(v.form) || s->perk_points!=points+1) goto fail;
    phase="purchase";
    if (!skills95_probe_tap(154,216,2) || !skills95_question() ||
        !skills95_probe_tap(240,216,8) || osk_ui_box_active() ||
        !osk_app_has_perk(v.form) || s->perk_points!=points || s->level!=level+1) goto fail;
    phase="refresh";
    v=skills95_view();
    if (skills95_refresh_pending() || v.owned!=1 || v.form!=OSK_PERK_ARMSMAN_2 ||
        !skills95_probe_shot("bought")) goto fail;
    OSK_LOGI("CTR95 skills PASS level %u -> %u stamina %.0f -> %.0f Armsman 1 points %u -> %u -> %u",
             level,level+1,before.av_max[2],osk_app_combat_info()->av_max[2],points,points+1,points);
    return true;
fail:
    OSK_LOGI("CTR95 skills FAIL %s tab %d frames %u box %d level %u points %u",
             phase,tab83,loaded_frames84,osk_ui_box_active(),
             s?(unsigned)s->level:0,s?(unsigned)s->perk_points:0);
    return false;
}
