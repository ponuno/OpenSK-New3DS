"""Exercise the CTR-only actor guards, pose cadence and lighting against reference values."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent
actor = (root / "../../actor/actor.c").read_text()


def section(start, end):
    a = actor.index(start)
    return actor[a:actor.index(end, a)]


src = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef uint32_t u32;
typedef float OskAnimMat34[12];
#define OSK_CTR 1
#include "light95.h"
enum {MODE_IDLE=0, OSK_ASET_DRAGON=1, ACTOR_PAL_CACHE_CAP=256};
typedef struct {
    int model_valid,mode,path_n,combat,combat_dead,talking,q_dir,q_act,q_glides,q_faces,q_tied,q_fly;
    int furn_state,rag,arm_out,bl_on,set,ref_id,hand_ik_on[2],attach_count,prop_n,midpoint133,eligible133;
    float dist,speak_t,lip_t,walk_w,turn_w,fall_v;
    struct {int active;} flinch,getup;
    u32 last_anim_frame;
    OskAnimMat34 *model,*pal_cache;
} Actor;
typedef struct {int set_flags; struct {u32 bone_count;} skel;} AnimSet;
static struct {AnimSet sets[1]; u32 frame,look_ovr_n,scene_look_n; struct {int ref;} scene_look[1];} G;
static int follower,override=-1;
static int osk_actors_follower_state(int ref) {return follower;}
static int look_override(int ref) {return override;}
static unsigned skipped133,blended133;
""" + section("static int ambient133", "#endif") + r"""
int main(void) {
    OskAnimMat34 model[128]={0},cache[256]={0};
    Actor obj={.model_valid=1,.dist=900,.model=model,.pal_cache=cache,.ref_id=42}, *a=&obj;
    AnimSet *S=G.sets;
    S->skel.bone_count=128;
    assert(ambient133(a));
    #define GUARD(field) a->field=1; assert(!ambient133(a)); a->field=0
    GUARD(combat); GUARD(talking); GUARD(q_dir); GUARD(rag); GUARD(walk_w); GUARD(flinch.active);
    follower=1; assert(!ambient133(a)); follower=0;
    G.scene_look_n=1; G.scene_look[0].ref=42; assert(!ambient133(a)); G.scene_look_n=0;
    S->set_flags=1; assert(!ambient133(a)); S->set_flags=0;
    for (G.frame=0;G.frame<8;G.frame++) {
        int idle133=1,ambient=ambient133(a),draw_vis=1;
        float seen=a->dist;
        unsigned interval=1,i=0;
        if (G.frame==7) ambient=0;
""" + section("        int smooth=idle133", "#endif") + r"""
        if ((G.frame+i)%interval==0) {
            a->last_anim_frame=G.frame;
""" + section("            if (a->midpoint133)\n                memcpy", "#endif") + r"""
            for (int j=0;j<128;j++) for(int k=0;k<12;k++) model[j][k]=G.frame;
        }
        const OskAnimMat34 *render_model=model;
        int can_cache=1;
""" + section("        if (a->midpoint133) {\n            for", "#endif") + r"""
        assert(render_model[127][11]==(G.frame==7?7:G.frame?G.frame-1:0));
        assert(can_cache==!a->midpoint133 && model[127][11]==a->last_anim_frame);
    }
    assert(skipped133==3 && blended133==3);
    for (int i=-128;i<=256;i++) for (int loss=0;loss<256;loss++) {
        float dot=i/127.f;
        for(int j=0;j<2;j++) assert(light_model135(dot,loss)==light95_model(dot,loss));
    }
    assert(light_hits135>=light_checks135/2);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "check"
    subprocess.run(["gcc", "-O1", "-fsanitize=address,undefined", "-I", root, "-x", "c",
                    "-", "-lm", "-o", exe], input=src, text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS: ambient guards, midpoint, immediate exit, all 256 ambient loss values")
