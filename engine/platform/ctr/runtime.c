#include <3ds.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core/os.h"
#include "core/log.h"
#include "platform/platform.h"
#include "platform/thread.h"
#include "platform/vmem_os.h"
#include "audio/device.h"
#include "timing.h"

CtrWaitTicks ctr_wait;
void *ctr_game_tls;
static void timed_lock(LightLock *lock) {
    if (!LightLock_TryLock(lock)) return;
    u64 t=svcGetSystemTick();
    LightLock_Lock(lock);
    ctr_account(&ctr_wait.lock,t);
}

u64 osk_os_time_us(void) {
    u64 t=svcGetSystemTick();
    return t/SYSCLOCK_ARM11*1000000 + t%SYSCLOCK_ARM11*1000000/SYSCLOCK_ARM11;
}
u32 osk_os_thread_id(void) {
    u32 id=0;
    svcGetThreadId(&id,CUR_THREAD_HANDLE);
    return id;
}
void osk_os_sleep_us(u32 us) {
    u64 t=svcGetSystemTick();
    svcSleepThread((s64)us*1000);
    ctr_account(&ctr_wait.sleep,t);
}
void osk_os_console(int level,const char *line) {
    if (level>=OSK_LOG_ERROR) printf("%s\n",line);
}
const char *osk_os_default_log_path(void) { return NULL; }
void osk_os_lock(OskOsLock *l) {
    int empty=0;
    if (atomic_compare_exchange_strong(&l->state,&empty,1)) {
        LightLock_Init((LightLock *)l->storage);
        atomic_store(&l->state,2);
    }
    while (atomic_load(&l->state)!=2) svcSleepThread(1000);
    timed_lock((LightLock *)l->storage);
}
void osk_os_unlock(OskOsLock *l) { LightLock_Unlock((LightLock *)l->storage); }

struct OskThread {
    Thread handle;
    OskThreadFn fn;
    void *arg;
    bool detached;
};
static void run(void *arg) {
    OskThread *t=arg;
    int rc=t->fn(t->arg);
    if (t->detached) free(t);
    threadExit(rc);
}
static OskThread *start(OskThreadFn fn,void *arg,int priority,u32 stack,bool detached,int core) {
    OskThread *t=calloc(1,sizeof *t);
    if (!t) return NULL;
    t->fn=fn; t->arg=arg; t->detached=detached;
    int prio=0x30+priority/2;
    if (prio>0x3f) prio=0x3f;
    if (!stack) stack=OSK_THREAD_DEFAULT_STACK;
    Thread h=NULL;
    if (core==1) {
        Result r=APT_SetAppCpuTimeLimit(25);
        if (R_SUCCEEDED(r)) h=threadCreate(run,t,stack,prio,1,detached);
        OSK_LOGI("CTR91 osk_io APT 25 result %08lx core1 created %d",(unsigned long)r,h!=NULL);
    } else if (core==2) {
        bool n3ds=false;
        if (R_SUCCEEDED(APT_CheckNew3DS(&n3ds)) && n3ds)
            h=threadCreate(run,t,stack,prio,2,detached);
        OSK_LOGI("CTR96 New3DS %d core2 created %d",n3ds,h!=NULL);
    }
    if (!h) h=threadCreate(run,t,stack,prio,-2,detached);
    if (!h) { free(t); return NULL; }
    if (!detached) t->handle=h;
    return t;
}
int osk_os_thread_start(const char *name,int (*fn)(void *),void *arg) {
    return start(fn,arg,OSK_PRIO_LOW,0,true,-2)?0:-1;
}
OskThread *osk_thread_create(const char *name,OskThreadFn fn,void *arg,int prio,u32 mask,u32 stack) {
    /* Stream refills can preempt gameplay but not the PCM mixer (0x28). */
    if (name && !strcmp(name,"osk_audio_io")) prio=OSK_PRIO_HIGH/2;
    int core=name && !strcmp(name,"osk_io")?1:mask==OSK_CORE_2?2:-2;
    return start(fn,arg,prio,stack,false,core);
}
int osk_thread_join(OskThread *t) {
    if (!t || R_FAILED(threadJoin(t->handle,UINT64_MAX))) return -1;
    int rc=threadGetExitCode(t->handle);
    threadFree(t->handle);
    free(t);
    return rc;
}
void osk_thread_describe(const OskThread *t,char *out,u32 cap) {
    if (cap) snprintf(out,cap,"CTR thread %lu",(unsigned long)threadGetHandle(t->handle));
}
int osk_thread_set_cores(OskThread *t,u32 mask) { return -1; }
int osk_core3_probe(char *why,u32 cap) {
    if (why && cap) snprintf(why,cap,"CTR scheduler");
    return 0;
}
void osk_thread_sleep_us(u32 us) { osk_os_sleep_us(us); }
void osk_mutex_init(OskMutex *m) { LightLock_Init((LightLock *)m); }
void osk_mutex_destroy(OskMutex *m) {}
void osk_mutex_lock(OskMutex *m) { timed_lock((LightLock *)m); }
void osk_mutex_unlock(OskMutex *m) { LightLock_Unlock((LightLock *)m); }
void osk_sem_init(OskSemaphore *s,u32 initial) {
    Handle h;
    if (R_FAILED(svcCreateSemaphore(&h,initial,INT32_MAX))) abort();
    s->opaque[0]=h;
}
void osk_sem_destroy(OskSemaphore *s) { svcCloseHandle(s->opaque[0]); }
void osk_sem_signal(OskSemaphore *s,u32 count) {
    s32 old;
    if (count && R_FAILED(svcReleaseSemaphore(&old,s->opaque[0],count))) abort();
}
void osk_sem_wait(OskSemaphore *s) {
    u64 t=svcGetSystemTick();
    if (R_FAILED(svcWaitSynchronization(s->opaque[0],UINT64_MAX))) abort();
    ctr_account(&ctr_wait.sem,t);
}
int osk_sem_wait_timeout(OskSemaphore *s,u32 us) {
    u64 t=svcGetSystemTick();
    int ok=R_SUCCEEDED(svcWaitSynchronization(s->opaque[0],(s64)us*1000));
    ctr_account(&ctr_wait.sem,t);
    return ok;
}
OskResult osk_vmem_os_alloc(OskVmemType type,size_t size,void **base,s32 *uid) {
    size_t align=osk_vmem_alignment(type);
    *uid=type!=OSK_VMEM_MAIN_CACHED;
    *base=*uid?linearMemAlign(size,align):memalign(align,size);
    return *base?OSK_OK:OSK_ERR_NOMEM;
}
void osk_vmem_os_free(void *base,s32 uid) {
    if (uid) linearFree(base); else free(base);
}
const char *osk_data_root(void) { return "sdmc:/3ds/OpenSK58/"; }
void osk_platform_get_clocks(OskClocks *out) { memset(out,0,sizeof *out); }
