"""Use the host ragdoll fixture and actual collision queries with two consumers."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[3]
ai = (root/"engine/quest/quest_ai.c").read_text()
src = r"""
#include <assert.h>
#include <pthread.h>
#define main unused_rag_test
#include "tests/actor_ragdoll_test.c"
#undef main
#define MAX_RAGS 8
#define RAG_RUSH_STEPS 1
#define RAG_FALLS 1
#define OSK_ASET_DRAGON 1
int rag175, sample144=1;
unsigned ragFrames175,ragJobs175;
typedef struct {int active,rag,rag_slot,rag_placed,visible,draw_culled,set; float dist;} Actor;
static struct {
    Actor actors[8];
    struct {unsigned set_flags;} sets[2];
    OskRagdoll *rags;
    OskCollisionWorld *col;
    float dt;
} G;
static int ctr_anim148_ready(void){return 1;}
static void (*work)(void*);
static void *run(void *arg){work(arg);return NULL;}
static void ctr_anim148_run(void (*fn)(void*),void *base,unsigned stride,unsigned n){
    pthread_t t;
    work=fn;
    assert(!pthread_create(&t,NULL,run,base));
    for(unsigned i=1;i<n;i++)fn((u8*)base+i*stride);
    assert(!pthread_join(t,NULL));
}
#include "app/ctr/rag175.h"
#define KV_ABILITY 17
#define OSK_PLAYER_REF 20
#define OSK_Q_ABILITIES 512
typedef struct {int bind,abil_known;u32 kv_cap,nabil;struct {u32 kind,a,b,val;} kv[512];
    struct {u32 mgef,actor;u16 n;} abil[512];} OskQuestSys;
""" + ai[ai.index("static u32 ability_list("):ai.index("/* An effect's script hears")] + r"""
""" + ai[ai.index("static int linear_effect175"):ai.index("int osk_quest_any_player_effect175")].replace("linear_effect175","osk_quest_any_player_effect175") + ai[ai.index("static s32 ability_object("):ai.index("static OskScriptValue ability_object_new")] + r"""
int main(void){
    OskQuestSys q={.bind=1,.kv_cap=512};
    const u32 ids[]={9,13,22,33};
    for(int trial=0;trial<10000;trial++){
        q.abil_known=0;
        unsigned i=rand()%512;
        q.kv[i].kind=rand()%20;q.kv[i].val=rand()%2?20:21;
        q.kv[i].a=rand()%64;q.kv[i].b=rand()%512;
        int any=0;
        for(i=0;i<4;i++)any|=ability_object(&q,ids[i],20)>=0;
        assert(any==osk_quest_any_player_effect175(&q,ids));
    }
    setup();
    static OskRagdoll actual[8],ref[8];
    G.rags=actual;G.col=test_world();G.dt=1.f/60.f;G.sets[1].set_flags=1;
    const float v[]={-500,-500,0,500,-500,0,500,500,0,-500,500,0};
    const u16 idx[]={0,1,2,0,2,3};
    const OskColShape *shape=test_shape(v,4,idx,2);
    u16 slots[8];
    for(unsigned i=0;i<8;i++){
        slots[i]=i;
        G.actors[i]=(Actor){1,1,8-i,i%2,i%3==0,0,i%2,1400.f};
    }
    rag175=1;
    dispatch175(slots,1);assert(!count175);
    slots[1]=0;dispatch175(slots,2);assert(!count175);slots[1]=1;
    for(int dense=0;dense<2;dense++){
        for(int i=0;i<(dense?55:1);i++)osk_collision_add_instance(G.col,shape,NULL,1,i+1);
        for(unsigned i=0;i<8;i++){
            float w[12];place(w,i*20,0,i*3);
            assert(osk_ragdoll_start(&ref[i],g_def,11,&g_skel,(const OskAnimMat34*)g_model,w,NULL));
        }
        memcpy(actual,ref,sizeof ref);
        for(unsigned frame=0;frame<100;frame++){
            unsigned n=2+frame%7,done[8];
            rag175=0;
            for(unsigned i=0;i<n;i++){
                OskRagdoll *r=ref+7-i;
                r->grip=(i%2 && r->t>1.f)?0.4f*(r->t-1.f):0.f;
                done[i]=osk_ragdoll_step(r,G.col,(i%2 || i%3)?1.f/30.f:1.f/60.f);
            }
            rag175=1;dispatch175(slots,n);
            assert(count175==n);
            for(unsigned i=0;i<n;i++)assert(result175(actual+7-i)->landed==done[i]);
            assert(!memcmp(ref,actual,sizeof ref));
        }
    }
    free((void*)shape);free(G.col);
    printf("PASS %u ragdoll jobs, dense and sparse contacts, 10000 ability lookups\n",ragJobs175);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp)/"test"
    san = "thread" if "--tsan" in sys.argv else "address,undefined"
    subprocess.run(["cc","-O2","-g","-no-pie","-pthread","-fsanitize="+san,"-I.","-Iengine",
                    "-Ishared/include","-DOSK_CTR=1","-ffunction-sections","-Wl,--gc-sections",
                    "-x","c","-","engine/game/collision.c","engine/game/ragdoll.c","-x","none",
                    "-Lbuild/host/engine","-losk_anim","-losk_core","-lm","-o",exe],
                   input=src,text=True,cwd=root,check=True)
    subprocess.run([exe],check=True,timeout=90)
