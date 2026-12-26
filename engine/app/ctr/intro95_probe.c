/* Link into osk-sim. Only simulate the player's input and editor confirmation. */
#include "intro95.h"
#include "actor/actor.h"
#include "core/math.h"
#include <math.h>
#include <stdlib.h>
#include <unistd.h>

extern OskResult __real_osk_app_init(const OskAppConfig *);
OskResult __wrap_osk_app_init(const OskAppConfig *cfg) {
    OskAppConfig c=*cfg;
    c.detail_radius=1; c.terrain_radius=2;
    c.budget_mesh_mb=14; c.budget_texture_mb=2; c.budget_terrain_mb=3;
    c.budget_collision_mb=2; c.max_draws=2048;
    return __real_osk_app_init(&c);
}

extern const OskAppFrame *__real_osk_app_frame(const OskInput *,f32);
static bool chargen93_tick(void) {
    return __real_osk_app_frame(&(OskInput){0},1.f/30)!=NULL;
}
#include "chargen93_core.h"

const OskAppFrame *__wrap_osk_app_frame(const OskInput *input,f32 dt) {
    static bool started,edited;
    static unsigned riding;
    static float z,yaw;
    if (!started) {
        if (!intro95_begin()) exit(2);
        started=true;
    }
    OskInput in=*input;
    f32 p[3];
    const OskQuestSys *qs=osk_quest_app_sys();
    if (osk_quest_player_vehicle(qs,p) &&
        !(osk_quest_player_controls(qs)&OSK_QCTL_LOOKING)) {
        riding++;
        if (riding>600 && riding<=630) in.ry=.55f;
        if (riding>630 && riding<=660) in.ry=-.55f;
        if (riding>720 && riding<=735) in.rx=.65f;
        if (riding>735 && riding<=750) in.rx=-.65f;
    }
    const OskAppFrame *f=__real_osk_app_frame(&in,dt);
    if (!f) exit(3);
    /* A --fast load can spin for thousands of frames before WSL finishes IO. */
    if (f->transition==OSK_APP_TRANSITION_LOADING) usleep(1000);
    intro95_trace(f);
    if (riding==600) z=f->view.view[10];
    if (riding==630 || riding==660)
        OSK_LOGI("intro95: pitch test %u delta=%.4f",riding,f->view.view[10]-z);
    if (riding==720 || riding==735 || riding==750) {
        u32 vehicle=0;
        f32 rot[3],head[3],matrix[9];
        if (!osk_quest_rider_vehicle(qs,0x14,p,rot,&vehicle)) exit(6);
        /* REFR z rotates the other way; use the local +Y like ride_player. */
        osk_refr_rot3(rot,matrix);
        float angle=atan2f(-f->view.view[8],-f->view.view[9])-atan2f(matrix[1],matrix[4]);
        if (riding==720) {
            yaw=angle;
            u64 clip=osk_quest_actor_idle_clip(qs,0x14);
            OSK_LOGI("intro95: vehicle=%08x clip=%016llx head=%d",(unsigned)vehicle,
                     (unsigned long long)clip,clip && osk_actors_idle_bone(clip,"NPC Head [Head]",head));
        } else OSK_LOGI("intro95: yaw test %u delta=%.4f",riding,
                         atan2f(sinf(angle-yaw),cosf(angle-yaw)));
    }
    if (osk_app_race_menu_requested()) {
        Chargen93 c;
        if (edited || !chargen93_begin(&c) || !c.new_game) exit(4);
        int paused=osk_app_is_paused();
        osk_app_pause(1);
        osk_app_race_menu_camera(1);
        if (!chargen93_tick() || !chargen93_apply(&c)) exit(5);
        osk_app_race_menu_camera(0);
        osk_app_race_menu_closed();
        osk_app_pause(paused);
        edited=true;
        OSK_LOGI("intro95: CTR editor confirmed race=%x",(unsigned)c.look.race);
        f=__real_osk_app_frame(&(OskInput){0},dt);
    }
    return f;
}
