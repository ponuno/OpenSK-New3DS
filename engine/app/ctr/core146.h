#pragma once
#include <stdatomic.h>
#include "platform/ctr/cpu160.h"

static void clock160(const char *phase) {
    s64 mhz=0,l2=0;
    Result a=svcGetSystemInfo(&mhz,0x10001,0);
    Result b=svcGetSystemInfo(&l2,0x10001,2);
    OSK_LOGI("CTR160 %s MHz %ld L2 %ld status %08lx/%08lx",phase,
        R_SUCCEEDED(a) && (mhz==268 || mhz==536 || mhz==804)?(long)mhz:-1L,
        R_SUCCEEDED(b) && (l2==0 || l2==1)?(long)l2:-1L,(unsigned long)a,(unsigned long)b);
}

/* One startup pass. Keep each slot alive even if its worker starts late. */
typedef struct {
    atomic_int go,started;
    int observed;
    u32 value;
    u64 elapsed;
} Probe146;
static Probe146 probes146[4];
static bool invalid_id146;

static void work146(void *arg) {
    Probe146 *p=arg;
    while (!atomic_load(&p->go)) svcSleepThread(100000);
    p->observed=svcGetProcessorID();
    atomic_store(&p->started,1);
    u64 start=svcGetSystemTick();
    u32 v=1;
    for (unsigned i=0;i<524288;i++) {
        v^=v<<13;
        v^=v>>17;
        v^=v<<5;
    }
    p->value=v;
    p->elapsed=svcGetSystemTick()-start;
}

static void probe146(void) {
    bool n3ds=false;
    s32 prio;
    if (R_FAILED(APT_CheckNew3DS(&n3ds)) || !n3ds ||
        R_FAILED(svcGetThreadPriority(&prio,CUR_THREAD_HANDLE)) || prio>=0x3f) return;
    OSK_LOGI("CTR146 main %ld priority %ld",(long)svcGetProcessorID(),(long)prio);
    for (int core=0;core<4;core++) {
        if (core==1 && R_FAILED(ctr_limit160())) {
            OSK_LOGI("CTR146 core 1 APT unavailable");
            continue;
        }
        Probe146 *p=&probes146[core];
        Thread h=threadCreate(work146,p,8192,prio<0x38?prio+8:0x3f,core,false);
        if (!h) {
            OSK_LOGI("CTR146 core %d create failed",core);
            continue;
        }
        /* Acquire a live handle before the worker can finish. Core 0 is
           the negative control: a lower priority thread should not run. */
        Handle handle=threadGetHandle(h);
        u64 begin=svcGetSystemTick();
        atomic_store(&p->go,1);
        while (!atomic_load(&p->started) && svcGetSystemTick()-begin<SYSCLOCK_ARM11/50) {}
        u64 delta=svcGetSystemTick()-begin;
        int parallel=atomic_load(&p->started) && delta<SYSCLOCK_ARM11/50;
        if (R_FAILED(svcWaitSynchronization(handle,500000000))) {
            OSK_LOGI("CTR146 core %d timeout",core);
            threadDetach(h);
            continue;
        }
        threadFree(h);
        if (core==3 && (unsigned)p->observed>3 && parallel) invalid_id146=true;
        OSK_LOGI("CTR146 core %d observed %d parallel %d spin_us %lu work_us %lu check %08lx",
            core,p->observed,parallel,(unsigned long)(delta*1000000/SYSCLOCK_ARM11),
            (unsigned long)(p->elapsed*1000000/SYSCLOCK_ARM11),(unsigned long)p->value);
    }
}
