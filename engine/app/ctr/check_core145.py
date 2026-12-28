"""Exercise the CTR mixer handoff with deterministic scheduler outcomes."""
from pathlib import Path
import subprocess
import tempfile

runtime = (Path(__file__).resolve().parents[2] / "platform/ctr/runtime.c").read_text()
src = r"""
#include <assert.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
typedef uint32_t u32;
typedef uint64_t u64;
typedef int *Thread;
typedef int Result;
typedef int (*OskThreadFn)(void *);
typedef struct OskThread OskThread;
#define OSK_LOGI(...) ((void)0)
#define R_SUCCEEDED(r) ((r)==0)
#define OSK_PRIO_LOW 16
#define OSK_PRIO_HIGH -16
#define OSK_CORE_2 4
#define OSK_THREAD_DEFAULT_STACK 65536
#define SYSCLOCK_ARM11 1000
static int id, calls, target, detached, mode, attempts;
static u64 ticks;
static u64 svcGetSystemTick(void) { return ticks; }
static void svcSleepThread(int ns) { ticks++; }
static int svcGetProcessorID(void) { return id; }
static int APT_CheckNew3DS(bool *b) { *b=mode!=5; return 0; }
static int APT_SetAppCpuTimeLimit(int n) { return 0; }
static void threadExit(int rc) { assert(rc==7); }
static void threadDetach(Thread h) { assert(h==&id); detached++; }
static void (*late)(void *);
static void *arg;
static Thread threadCreate(void (*fn)(void *),void *p,u32 stack,int prio,int core,bool detach) {
    assert(!detach && prio==0x28 && stack==65536);
    if (core==3) {
        attempts++;
        if (mode==1 || mode==4) return 0;
        if (mode==2) { late=fn; arg=p; return &id; }
    }
    if (core==2 && mode==4) return 0;
    id=mode==3 && core==3?0:core;
    fn(p);
    return &id;
}
""" + runtime[runtime.index("struct OskThread {"):runtime.index("int osk_thread_join(")] + r"""
static int mix(void *unused) { calls++; target=id; return 7; }
int main(void) {
    for (mode=0; mode<8; mode++) {
        atomic_store(&state145,UNUSED145);
        calls=detached=attempts=0;
        ctr_mixer3_requested=mode!=6;
        OskThread *t=osk_thread_create(mode==7?"other":"osk_audio_mix",mix,NULL,-16,4,0);
        /* Old devices skip both New 3DS cores. */
        assert(t && calls==1 && target==(mode==0?3:(mode==4 || mode==5)?-2:2));
        assert(attempts==(mode<5));
        assert(detached==(mode==2 || mode==3));
        free(t);
        if (mode==2) { id=3; late(arg); assert(calls==1); }
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "check"
    subprocess.run(["cc", "-std=c11", "-fsanitize=address,undefined", "-no-pie",
                    "-x", "c", "-", "-o", exe], input=src, text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS: core 3, denied, late, wrong ID, default, older device, disabled, unrelated worker")
