#include <3ds.h>
#include <malloc.h>
#include <stdatomic.h>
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
#include "cpu160.h"

unsigned ctr_mode160;
int ctr_reader160=1;
Result ctr_limit160(void) {
    unsigned requested=ctr_mode160==1?30:25;
    Result r=APT_SetAppCpuTimeLimit(requested);
    if (R_FAILED(r) && requested==30) {
        OSK_LOGW("CTR160 APT 30 failed %08lx; retry 25",(unsigned long)r);
        r=APT_SetAppCpuTimeLimit(25);
    }
    return r;
}

static void reader_main160(void *arg);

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
bool ctr_mixer3_requested;
static void reader_main160(void *arg) {
    OSK_LOGI("CTR160 osk_io observed %ld",(long)svcGetProcessorID());
    run(arg);
}
/* One attempt per process. A late thread can only touch static state until
   it wins the handoff. On timeout the caller reuses t on the normal path. */
enum { UNUSED145, PENDING145, CANCEL145, RUN145, WRONG145 };
static atomic_int state145;
static int observed145;
static void mixer145(void *arg) {
    int pending=PENDING145;
    observed145=svcGetProcessorID();
    int result=observed145==3?RUN145:WRONG145;
    if (atomic_compare_exchange_strong(&state145,&pending,result) && result==RUN145)
        run(arg);
}
static Thread try145(OskThread *t,u32 stack,int prio) {
    int state=UNUSED145;
    if (!atomic_compare_exchange_strong(&state145,&state,PENDING145)) return NULL;
    Thread h=threadCreate(mixer145,t,stack,prio,3,false);
    if (!h) {
        atomic_store(&state145,CANCEL145);
        OSK_LOGI("CTR145 core3 create failed");
        return NULL;
    }
    u64 begin=svcGetSystemTick();
    while (atomic_load(&state145)==PENDING145 && svcGetSystemTick()-begin<SYSCLOCK_ARM11/10)
        svcSleepThread(100000);
    state=PENDING145;
    if (atomic_compare_exchange_strong(&state145,&state,CANCEL145)) {
        OSK_LOGI("CTR145 core3 timeout");
    } else {
        OSK_LOGI("CTR145 core3 observed %d",observed145);
        if (state==RUN145) return h;
    }
    threadDetach(h);
    return NULL;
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
        Result r=0;
        if (ctr_mode160==2) {
            h=threadCreate(reader_main160,t,stack,prio,2,detached);
            if (h) {
                ctr_reader160=2;
                r=APT_SetAppCpuTimeLimit(0);
            }
        }
        if (!h) {
            r=ctr_limit160();
            if (R_SUCCEEDED(r)) h=threadCreate(reader_main160,t,stack,prio,1,detached);
        }
        u32 limit=0;
        Result query=APT_GetAppCpuTimeLimit(&limit);
        OSK_LOGI("CTR160 mode %u target %d created %d set %08lx query %08lx limit %ld",
            ctr_mode160,ctr_reader160,h!=NULL,(unsigned long)r,(unsigned long)query,
            R_SUCCEEDED(query)?(long)limit:-1L);
    } else if (core==2 || core==3) {
        bool n3ds=false,on3=false;
        if (R_SUCCEEDED(APT_CheckNew3DS(&n3ds)) && n3ds) {
            if (core==3) h=try145(t,stack,prio);
            on3=h!=NULL;
            if (!h) h=threadCreate(run,t,stack,prio,2,detached);
        }
        if (!on3) OSK_LOGI("CTR96 New3DS %d core2 created %d",n3ds,h!=NULL);
        if (core==3) OSK_LOGI("CTR145 mixer target %d",on3?3:h?2:-2);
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
    if (ctr_mixer3_requested && core==2 && name && !strcmp(name,"osk_audio_mix")) core=3;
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
    if (why && cap) snprintf(why,cap,"CTR occlusion disabled on core 3");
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
const char *osk_data_root(void) { return "sdmc:/3ds/OpenSK/"; }
void osk_platform_get_clocks(OskClocks *out) { memset(out,0,sizeof *out); }
