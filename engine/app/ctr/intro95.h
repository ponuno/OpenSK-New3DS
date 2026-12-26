#pragma once
#include "app/app.h"
#include "quest/quest.h"
#include "core/log.h"
#include <stdbool.h>

#define INTRO95_MQ 0x3372bu

/* Same entry point as Vita New Game. No stage writes, teleport or timer. */
static bool intro95_begin(void) {
    if (!osk_quest_app_sys()) {
        OSK_LOGE("intro95: no quest system");
        return false;
    }
    osk_app_new_game(1);
    if (!osk_quest_app_sys() || !osk_quest_is_running(osk_quest_app_sys(),INTRO95_MQ)) {
        OSK_LOGE("intro95: MQ101 did not start");
        return false;
    }
    OSK_LOGI("intro95: MQ101 started, chargen=%d",osk_app_chargen_available());
    return true;
}

static void intro95_trace(const OskAppFrame *f) {
    static int stage=-1,cart=-1,menu=-1;
    static unsigned frames;
    const OskQuestSys *qs=osk_quest_app_sys();
    if (!qs || !f) return;
    f32 pos[3];
    int s=osk_quest_get_stage(qs,INTRO95_MQ),v=osk_quest_player_vehicle(qs,pos);
    int m=osk_app_race_menu_requested()?2:osk_app_race_menu()->open?1:0;
    if (s!=stage || v!=cart || m!=menu || frames%900==0)
        OSK_LOGI("intro95: frame=%u stage=%d cart=%d disabled=%02x menu=%d player=%.0f %.0f %.0f",
                 frames,s,v,(unsigned)osk_quest_player_controls(qs),m,
                 f->player_pos[0],f->player_pos[1],f->player_pos[2]);
    frames++;
    stage=s; cart=v; menu=m;
}
