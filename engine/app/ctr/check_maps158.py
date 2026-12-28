"""Use the CTR staging queue with a real pthread and a byte-exact mock SD source."""
from pathlib import Path
import subprocess
import tempfile
import sys

root = Path(__file__).parent.resolve()
src = r"""
#include <assert.h>
#include <malloc.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint64_t u64;
typedef uint16_t u16;
typedef uint8_t u8;
typedef sem_t LightEvent;
typedef pthread_t *Thread;
static pthread_t worker;
static void (*job)(void *);
static void *launch(void *arg){job(arg);return NULL;}
static Thread threadCreate(void (*f)(void *),void *arg,unsigned stack,int prio,int core,bool detached){
    assert(stack==32768 && prio==0x36 && core==1 && !detached);
    job=f;
    assert(!pthread_create(&worker,NULL,launch,arg));
    return &worker;
}
#define threadJoin(t,n) assert(!pthread_join(*(t),NULL))
#define threadFree(t) ((void)0)
#define LightEvent_Init(e,mode) assert(!sem_init(e,0,0))
#define LightEvent_Signal(e) assert(!sem_post(e))
#define LightEvent_Wait(e) assert(!sem_wait(e))
#define OSK_LOGI(...) ((void)0)
enum { SYSCLOCK_ARM11=1000000, OSK_PASS_OPAQUE, OSK_PASS_ALPHA_TEST, OSK_MESH_MAGIC };
static atomic_uint ticks;
#define svcGetSystemTick() atomic_fetch_add(&ticks,1)
static bool residency121=true;
static int ctr_reader160=1;
static struct {int fd;u64 size;} map_file={1,128*32768};
static struct {unsigned w,h,stream; bool packed,rgb; struct {int data;} tex;} maps[128];
typedef struct {unsigned magic,material_offset,material_count,submesh_offset,submesh_count;} OskMeshHeader;
typedef struct {u64 diffuse_key;} OskMaterial;
typedef struct {unsigned material;} OskSubmesh;
typedef struct {uintptr_t mesh; unsigned lod,particles,bones,pass,submesh;} OskDrawItem;
typedef struct {struct {unsigned count; OskDrawItem *items;} draws;} OskAppFrame;
static unsigned ctr_sky_map(u64 key){assert(key<128);return key;}
#define C3D_TexCalcMaxLevel(w,h) 4
#define C3D_TexCalcTotalSize(n,l) ((n)+2720)
static sem_t entered,release;
static atomic_bool block,fail;
static pthread_t main_thread;
static int osk_file_read_at(void *file,unsigned off,u8 *dst,unsigned bytes){
    assert(file==&map_file && off+bytes<=map_file.size);
    if(!pthread_equal(pthread_self(),main_thread)){
        if(atomic_load(&block)){LightEvent_Signal(&entered);LightEvent_Wait(&release);}
        if(atomic_load(&fail))return -1;
    }
    memset(dst,off/32768,bytes);
    return bytes;
}
#include "maps158.h"
static void complete(void){
    while(!atomic_load(&io158.done))sched_yield();
    finish158();
}
static void check(unsigned id){
    static u8 dst[BYTES158];
    unsigned n=maps[id].packed?(maps[id].rgb?10912:16384):32768;
    memset(dst,0,n);
    assert(read158(id,dst,n));
    for(unsigned i=0;i<n;i++)assert(dst[i]==id);
}
int main(void){
    main_thread=pthread_self();
    LightEvent_Init(&entered,0);LightEvent_Init(&release,0);
    struct Mesh {OskMeshHeader h;OskSubmesh sub;OskMaterial mat;} m={0};
    m.h=(OskMeshHeader){OSK_MESH_MAGIC,(u8 *)&m.mat-(u8 *)&m,1,(u8 *)&m.sub-(u8 *)&m,1};
    for(unsigned i=1;i<128;i++){
        maps[i].stream=i*32768;maps[i].w=maps[i].h=128;
        maps[i].packed=i%3!=0;maps[i].rgb=i%3==1;
    }
    check(1);
    start158();
    m.mat.diffuse_key=2;
    OskDrawItem item={.mesh=(uintptr_t)&m,.pass=OSK_PASS_OPAQUE};
    OskAppFrame f={{1,&item}};
    atomic_store(&io158.paused,true);
    ahead158(&f);schedule158();assert(!io158.active);
    atomic_store(&io158.paused,false);
    atomic_store(&block,true);
    ahead158(&f);schedule158();LightEvent_Wait(&entered);
    check(2);assert(io158.late==1 && !io158.hits);
    atomic_store(&block,false);LightEvent_Signal(&release);complete();
    assert(!io158.id[io158.slot]);
    atomic_store(&fail,true);
    hint158(&m.h);schedule158();complete();
    assert(io158.failed==1);atomic_store(&fail,false);check(2);
    for(unsigned k=0;k<2000;k++){
        unsigned id=1+k%127;
        m.mat.diffuse_key=id;hint158(&m.h);schedule158();
        assert(io158.active);complete();
        if(k%3)check(id);
    }
    assert(io158.hits==1333 && io158.evicted>0);
    for(unsigned k=0;k<10000;k++){
        m.mat.diffuse_key=1+k%127;
        hint158(&m.h);schedule158();
        if(k%7==0)check(m.mat.diffuse_key);
        assert(io158.tail-io158.head<=HINTS158);
    }
    stop158();assert(!io158.thread && !io158.data);
    check(3);
    printf("PASS: %u submissions, %u hits, %u late; shutdown, HOME, error and fallback\n",
           io158.submitted,io158.hits,io158.late);
}
"""
san = "thread" if "--tsan" in sys.argv else "address,undefined"
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-I", str(root), "-pthread", "-O2", "-Wall", "-Werror",
                    "-fsanitize="+san, "-x", "c", "-", "-o", "check"],
                   cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True, timeout=60)
