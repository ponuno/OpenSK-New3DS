#include <3ds.h>
#include <stdatomic.h>
#include "core/log.h"
#include "anim148.h"

/* The mixer runs at 0x28 and can preempt this worker at any point.
 * The game owns the queue except between the start and done events. */
static struct {
    Thread thread;
    Handle handle;
    LightEvent start,done;
    atomic_uint next;
    atomic_int startup;
    int observed;
    void (*job)(void *);
    void (*geometry)(void *);
    void *geometry_arg;
    unsigned char *base;
    unsigned stride,count,taken;
    unsigned frames,batches,worker;
    u64 wall,wait;
} q;

static unsigned consume(void) {
    unsigned taken=0;
    for (;;) {
        unsigned i=atomic_fetch_add_explicit(&q.next,1,memory_order_relaxed);
        if (i>=q.count) return taken;
        q.job(q.base+i*q.stride);
        taken++;
    }
}

static void worker(void *unused) {
    (void)unused;
    q.observed=svcGetProcessorID();
    int pending=0;
    if (!atomic_compare_exchange_strong(&q.startup,&pending,1)) return;
    for (;;) {
        LightEvent_Wait(&q.start);
        if (q.geometry) {
            q.geometry(q.geometry_arg);
            LightEvent_Signal(&q.done);
            continue;
        }
        if (!q.job) return;
        q.taken=consume();
        LightEvent_Signal(&q.done);
    }
}

void ctr_anim148_init(int automated) {
    bool n3ds=false;
    if (R_FAILED(APT_CheckNew3DS(&n3ds)) || !n3ds) return;
    LightEvent_Init(&q.start,RESET_ONESHOT);
    LightEvent_Init(&q.done,RESET_ONESHOT);
    q.thread=threadCreate(worker,NULL,65536,0x33,3,false);
    if (!q.thread) {
        OSK_LOGW("CTR148 core 3 unavailable, serial animation");
        return;
    }
    q.handle=threadGetHandle(q.thread);
    u64 start=svcGetSystemTick();
    while (!atomic_load(&q.startup) && svcGetSystemTick()-start<SYSCLOCK_ARM11/10)
        svcSleepThread(100000);
    int pending=0;
    if (atomic_compare_exchange_strong(&q.startup,&pending,-1)) {
        threadDetach(q.thread);
        q.thread=NULL;
        OSK_LOGW("CTR148 timeout, serial animation");
        return;
    }
    /* Azahar can return 0 here after reporting an impossible ID during
       the concurrent startup probe. Only scripted tests allow that case. */
    int allow=q.observed==3 || automated;
    OSK_LOGI("CTR148 observed %d automated %d enabled %d",q.observed,automated,allow);
    if (!allow) ctr_anim148_stop();
}

int ctr_anim148_ready(void) { return q.thread!=NULL; }

/* The actor pass has already joined. One frame owns the buffers until
   the game thread joins again before reading the current LOD table. */
void ctr_geometry149_start(void (*job)(void *),void *arg) {
    q.geometry=job;
    q.geometry_arg=arg;
    LightEvent_Signal(&q.start);
}
void ctr_geometry149_join(void) {
    LightEvent_Wait(&q.done);
    q.geometry=NULL;
}

void ctr_anim148_run(void (*job)(void *),void *base,unsigned stride,unsigned count) {
    q.job=job;
    q.base=base;
    q.stride=stride;
    q.count=count;
    atomic_store(&q.next,0);
    u64 begin=svcGetSystemTick();
    LightEvent_Signal(&q.start);
    unsigned local=consume();
    u64 join=svcGetSystemTick();
    LightEvent_Wait(&q.done);
    u64 end=svcGetSystemTick();
    q.wall+=end-begin;
    q.wait+=end-join;
    q.batches+=count;
    q.worker+=q.taken;
    if (local+q.taken!=count) OSK_LOGE("CTR148 incomplete queue");
    q.frames++;
}

void ctr_anim148_stop(void) {
    if (!q.thread) return;
    q.job=NULL;
    LightEvent_Signal(&q.start);
    svcWaitSynchronization(q.handle,UINT64_MAX);
    threadFree(q.thread);
    q.thread=NULL;
    double ms=1000./SYSCLOCK_ARM11/(q.frames?q.frames:1);
    OSK_LOGI("CTR148 frames %u worker %u batches %u wall %.3f wait %.3f ms",
             q.frames,q.worker,q.batches,q.wall*ms,q.wait*ms);
}
