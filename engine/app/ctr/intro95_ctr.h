#pragma once
#include "intro95.h"

/* These shortcuts normally go straight to CTR UI before quest_filter_input.
 * Don't consume input belonging to a script box, dialogue or an open menu. */
static void intro95_keys(u32 *held,u32 *down) {
    const OskQuestSys *qs=osk_quest_app_sys();
    if (!qs || tab83 || osk_ui_active() || osk_ui_box_active() ||
        osk_ui_quantity_active() || osk_dialogue_active()) return;
    u32 ctl=osk_quest_player_controls(qs),mask=0;
    if (ctl&OSK_QCTL_MENU) mask|=KEY_DUP|KEY_SELECT|KEY_TOUCH;
    if (ctl&OSK_QCTL_JOURNAL) mask|=KEY_ZL|KEY_TOUCH;
    *down&=~mask;
    *held&=~mask;
}

/* Upstream has a second, blocking race menu when chargen.osk is absent.
 * Give its D-pad and A to quest_filter_input, never complete the quest here. */
static bool intro95_pick(u32 held,u32 down) {
    circlePosition zero={0};
    if (!play_tick(pad56(held,down,zero,zero))) return false;
    const OskAppRaceMenu *r=osk_app_race_menu();
    if (r->open) {
        background88(JOURNAL83);
        label83(0,40,320,silver83,"MQ101",true);
        label83(0,94,320,gold83,r->race_name,true);
        label83(0,158,320,white83,"<    >       A",true);
    } else home83(NULL);
    show83(NULL);
    return true;
}
