#include "world/world.h"
#include "world/world_prop.h"
#include "script/script_vm.h"
#include "quest/quest.h"

// Test 46: inside Bleak Falls Barrow (0x371DE), after dungeon.h's interior check, solve the pillar
// puzzle the way tests/test_bleak_falls_live.cpp's pillars() does: rotate the three pillars
// (snake, snake, whale), check ::numPillarsSolved_var reaches 3, pull the lever, verify the gate
// plays "open". Included after dungeon.h: uses town.h's step/idle/settle/scene and main.c's OSK_LOGI.
// No quest stage is forced and no state is mutated: only teleports, right-stick aim and CROSS.
enum { PUZZLE_BARROW=0x371DE, PUZZLE_P0=0xAA8CB, PUZZLE_P1=0xAA8CC, PUZZLE_P2=0xAA8CD,
       PUZZLE_LEVER=0xAA8C3, PUZZLE_GATE=0x3B9F1 };

/* Where a placed reference stands (the centre of its bounding sphere), as the test's mid(). */
static bool puzzle_mid(u32 ref, float p[3]) {
    const OskWorldCell *cells[64];
    u32 n=osk_world_ready_cells(cells,64);
    for (u32 i=0;i<n;i++)
        for (u32 k=0;k<cells[i]->ref_count;k++)
            if (cells[i]->refs[k].form_id==ref) {
                p[0]=cells[i]->refs[k].sphere[0];
                p[1]=cells[i]->refs[k].sphere[1];
                p[2]=cells[i]->refs[k].sphere[2];
                return true;
            }
    return false;
}

/* The reference's yaw in degrees, as the test's turned(). */
static float puzzle_turned(u32 ref) {
    float m[12]={0};
    if (!osk_world_ref_matrix(ref,m)) return 0.f;
    return atan2f(m[4],m[0])*57.29578f;
}

/* Prop state, as the test's prop(). Returns 1 when the reference has moved. */
static bool puzzle_prop(u32 ref, OskWorldPropState *st) {
    memset(st,0,sizeof *st);
    return osk_world_prop_state(ref,st)!=0;
}

/* A script variable on a reference, as the test's var(). -999 when absent. */
static int puzzle_var(u32 ref, const char *name) {
    OskScriptVM *vm=osk_quest_app_vm();
    if (!vm) return -999;
    u32 id=osk_script_name(vm,name);
    if (id==OSK_SCR_NONE) return -999;
    OskScriptValue v;
    memset(&v,0,sizeof v);
    return osk_script_form_get_var(vm,ref,0,id,&v)==OSK_OK ? v.v.i : -999;
}

/* Current view yaw/pitch from the frame's view matrix, as the test's look(). */
static void puzzle_look(float *yaw, float *pitch) {
    const float f[3]={-scene->view.view[8],-scene->view.view[9],-scene->view.view[10]};
    *yaw=atan2f(f[0],f[1]);
    *pitch=asinf(f[2]);
}

static float puzzle_wrap(float a) {
    while (a>3.14159265f) a-=6.2831853f;
    while (a<-3.14159265f) a+=6.2831853f;
    return a;
}

/* Turn the view onto p with the right stick, as the test's aim(). */
static bool puzzle_aim(const float p[3], int max) {
    for (int i=0;i<max;i++) {
        float yaw,pitch;
        puzzle_look(&yaw,&pitch);
        const float *e=scene->view.cam_pos;
        float d[3]={p[0]-e[0],p[1]-e[1],p[2]-e[2]};
        float dy=puzzle_wrap(atan2f(d[0],d[1])-yaw);
        float dp=atan2f(d[2],hypotf(d[0],d[1]))-pitch;
        if (fabsf(dy)<0.01f && fabsf(dp)<0.01f) return true;
        float rx=0.f,ry=0.f;
        if (fabsf(dy)>=0.01f) {
            rx=dy*8.f;
            rx=rx>1.f?1.f:rx<-1.f?-1.f:rx;
            if (fabsf(rx)<0.12f) rx=rx<0.f?-0.12f:0.12f;
        }
        if (fabsf(dp)>=0.01f) {
            ry=dp*8.f;
            ry=ry>1.f?1.f:ry<-1.f?-1.f:ry;
            if (fabsf(ry)<0.12f) ry=ry<0.f?-0.12f:0.12f;
        }
        if (!step_input((OskInput){.rx=rx,.ry=ry})) return false;
    }
    return false;
}

/* Stand at (x,y,z), aim at ref, verify the crosshair is on it, press CROSS: the test's use(). */
static bool puzzle_use(u32 ref, float x, float y, float z, float up, int after) {
    float p[3];
    if (!puzzle_mid(ref,p)) return false;
    osk_app_teleport((float[]){x,y,z},0.f);
    if (!idle(20)) return false;
    p[2]+=up;
    if (!puzzle_aim(p,90)) OSK_LOGI("CTR91 puzzle aim tolerance missed");
    if (!idle(3)) return false;
    const OskAppItemInfo *ii=osk_app_item_info();
    bool on_target=ii && (ii->target_ref==ref || scene->door_target==ref || ii->prompt[0]);
    OSK_LOGI("CTR91 puzzle use %08lx at %.1f %.1f %.1f target %08lx prompt %d",
             (unsigned long)ref,x,y,z,ii?(unsigned long)ii->target_ref:0ul,
             ii?(int)ii->prompt[0]:0);
    if (!step(OSK_BTN_CROSS,0)) return false;
    if (!idle(after)) return false;
    return on_target;
}

/* The test's use_by(): stand at an offset from the reference, aim at it, CROSS. */
static bool puzzle_use_by(u32 ref, float dx, float dy, float dz, float up, int after) {
    float p[3];
    if (!puzzle_mid(ref,p)) return false;
    return puzzle_use(ref,p[0]+dx,p[1]+dy,p[2]+dz,up,after);
}

static bool puzzle(void) {
    /* Called inside the barrow after dungeon.h's interior check. */
    if (!scene || !scene->interior || scene->location_form!=PUZZLE_BARROW) {
        OSK_LOGI("CTR91 puzzle FAIL not inside %08lx interior %u loc %08lx",
                 (unsigned long)PUZZLE_BARROW,scene?(unsigned)scene->interior:0,
                 scene?(unsigned long)scene->location_form:0ul);
        return false;
    }
    if (!idle(30)) return false;

    /* The gate starts shut (no "open" animation). */
    OskWorldPropState gate;
    bool had_gate=puzzle_prop(PUZZLE_GATE,&gate);
    bool gate_was_open=had_gate && gate.anim && gate.anim[0] && strcmp(gate.anim,"open")==0;
    OSK_LOGI("CTR91 puzzle gate before anim %s",
             (had_gate && gate.anim && gate.anim[0])?gate.anim:"(none)");

    /* Rotate the pillars: snake (P0) twice, snake (P1) twice, whale (P2) once.
       Each activation turns a pillar a third of the way round (120 degrees). */
    const u32 P[3]={PUZZLE_P0,PUZZLE_P1,PUZZLE_P2};
    for (int k=0;k<3;k++) {
        int turns=(k<2)?2:1;
        for (int n=0;n<turns;n++) {
            float was=puzzle_turned(P[k]);
            if (!puzzle_use_by(P[k],-110.f,0.f,-60.f,0.f,20)) {
                OSK_LOGI("CTR91 puzzle FAIL pillar %08lx turn %d use",(unsigned long)P[k],n);
                return false;
            }
            if (!idle(60)) return false;
            float now=puzzle_turned(P[k]);
            float delta=puzzle_wrap((now-was)/57.29578f);
            OSK_LOGI("CTR91 puzzle pillar %08lx turn %d %.1f -> %.1f (delta %.1f deg)",
                     (unsigned long)P[k],n,was,now,delta*57.29578f);
            if (!(fabsf(fabsf(delta)-2.0944f)<0.1f)) {
                OSK_LOGI("CTR91 puzzle FAIL rotation");
                return false;
            }
        }
    }

    /* All three pillars solved. */
    int solved=puzzle_var(PUZZLE_LEVER,"::numPillarsSolved_var");
    OSK_LOGI("CTR91 puzzle numPillarsSolved %d",solved);
    if (solved!=3) {
        OSK_LOGI("CTR91 puzzle FAIL pillars not solved");
        return false;
    }

    /* Pull the lever. */
    if (!puzzle_use_by(PUZZLE_LEVER,80.f,0.f,0.f,0.f,120)) {
        OSK_LOGI("CTR91 puzzle FAIL lever");
        return false;
    }

    /* The gate opens. */
    if (!idle(60)) return false;
    bool gate_open=puzzle_prop(PUZZLE_GATE,&gate) && gate.anim && gate.anim[0] &&
                   strcmp(gate.anim,"open")==0;
    OSK_LOGI("CTR91 puzzle gate after anim %s open %d",
             (gate.anim && gate.anim[0])?gate.anim:"(none)",(int)gate_open);

    bool ok=!gate_was_open && solved==3 && gate_open;
    OSK_LOGI("CTR91 puzzle %s",ok?"OK":"FAIL");
    return ok;
}
