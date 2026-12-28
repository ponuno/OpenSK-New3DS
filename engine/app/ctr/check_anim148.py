"""Run the actual CTR queue and actor partition with two host threads."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
actor = (root / "actor/actor.c").read_text()
queue = (root / "platform/ctr/anim148.c").read_text()
land = (root / "app/ctr/land_gpu.h").read_text()
start = actor.index("    const u32 total_work = n_rag + n_anim + n_copy;")
src = r"""
#include <assert.h>
#include <stdatomic.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
typedef uint64_t u64;
typedef unsigned u32;
typedef unsigned short u16;
typedef sem_t LightEvent;
typedef void *Thread;
typedef int Handle;
static atomic_uint ticks;
#define svcGetSystemTick() atomic_fetch_add(&ticks,1)
#define svcGetProcessorID() 3
#define LightEvent_Wait(e) assert(!sem_wait(e))
#define LightEvent_Signal(e) assert(!sem_post(e))
#define OSK_LOGE(...) assert(0)
""" + queue[queue.index("static struct {"):queue.index("void ctr_anim148_init")] + queue[
    queue.index("int ctr_anim148_ready"):queue.index("void ctr_anim148_stop")] + r"""
static struct { LightEvent fence; bool active,needsFence; u64 blocked; } job149;
static int acquired;
static void acquire_frame(void) { acquired++; }
""" + land[land.index("static void model_fence149"):land.index("static inline u64 model_stamp149")] + r"""
static unsigned generation,output;
static void geometry(void *arg) {
    unsigned n=*(unsigned *)arg;
    if (n%3) {
        model_fence149();
        model_fence149();
        assert(generation==n);
    }
    output=n;
}
static void *launch(void *arg) {worker(arg);return NULL;}
#define MAX_ACTORS 64
#define MAX_JOBS 8
#define OSK_CTR 1
#define AK_2H 2
typedef struct {int rag,beheaded,arm_kind,arm_out,combat,mc_on,staff_out;
                float guard_w,bl_w;} Actor;
typedef struct {unsigned first,count;} Batch;
static struct { Actor actors[64]; Batch batches[8]; u16 anim_list[64];
                struct {unsigned jobs_per_update;} cfg; } G;
static atomic_int seen[64];
static pthread_t main_thread;
static void anim_job(void *arg) {
    Batch *b=arg;
    for(unsigned i=b->first;i<b->first+b->count;i++) {
        unsigned slot=G.anim_list[i];
        assert(slot<64 && !atomic_fetch_add(&seen[slot],1));
        Actor *a=G.actors+slot;
        if (a->beheaded || a->combat || a->rag || a->guard_w)
            assert(pthread_equal(main_thread,pthread_self()));
    }
}
typedef struct {atomic_int pending;} OskJobCounter;
#define osk_jobs_submit(f,a,c) f(a)
#define osk_jobs_wait(c) ((void)0)
static void test(unsigned n,unsigned seed) {
    u16 anim_tmp[64],copy_tmp[64],rag_tmp[64];
    unsigned n_anim=0,n_copy=0,n_rag=0;
    memset(&G,0,sizeof G);
    G.cfg.jobs_per_update=4;
    for(unsigned i=0;i<n;i++) {
        Actor *a=G.actors+i;
        seed=1664525u*seed+1013904223u;
        if ((seed>>28)==1) {a->rag=1;rag_tmp[n_rag++]=i;continue;}
        if ((seed>>28)==2) a->guard_w=1;
        if ((seed>>28)==3) a->beheaded=1;
        if ((seed>>28)==4) a->combat=1;
        if (seed&2) anim_tmp[n_anim++]=i;
        else copy_tmp[n_copy++]=i;
    }
""" + actor[start:actor.index("    ACT144(animation);",start)] + r"""
    assert(nj<=8);
    for(unsigned i=0;i<64;i++) assert(atomic_exchange(&seen[i],0)==(i<n));
}
int main(void) {
    main_thread=pthread_self();
    test(64,7);
    sem_init(&q.start,0,0); sem_init(&q.done,0,0);
    pthread_t t;
    q.thread=&t;
    assert(!pthread_create(&t,NULL,launch,NULL));
    model_fence149();
    assert(acquired==1);
    for(unsigned i=0;i<10000;i++) {
        test(i%65,i);
        sem_init(&job149.fence,0,0);
        job149.active=job149.needsFence=true;
        ctr_geometry149_start(geometry,&i);
        generation=i;
        LightEvent_Signal(&job149.fence);
        ctr_geometry149_join();
        job149.active=false;
        assert(output==i && acquired==1 && job149.needsFence==(i%3==0));
        sem_destroy(&job149.fence);
    }
    q.job=NULL;
    LightEvent_Signal(&q.start);
    assert(!pthread_join(t,NULL));
    assert(q.frames && q.worker && q.worker<q.batches);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "anim"
    subprocess.run(["cc", "-std=c11", "-O1", "-pthread", "-fsanitize=address,undefined",
                    "-no-pie", "-x", "c", "-", "-o", exe], input=src, text=True, check=True)
    subprocess.run([exe], check=True, timeout=30)
print("PASS: fallback, 10000 alternating animation/geometry dispatches, exactly once, main-only actors, GPU fence, join")
