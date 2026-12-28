"""Compare the two-consumer vertex pass with the original scalar CTR loop."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).parent.resolve()
land = (root / "land_gpu.h").read_text()
uv = land[land.index("static inline __attribute__((always_inline)) float model_uv"):
          land.index('#include "vertices156.h"')]
begin = land.index("        for (u32 j=0;j<s->vertex_count", land.index("} else if ((!split156"))
scalar = land[begin:land.index("        model_split149(VERT144,&vertex144);", begin)]
src = r"""
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <semaphore.h>
#include <stdatomic.h>
#include "light95.h"
typedef uint64_t u64;
typedef uint32_t u32;
typedef uint16_t u16;
typedef int16_t s16;
typedef int8_t s8;
typedef uint8_t u8;
typedef sem_t LightEvent;
static atomic_uint ticks;
#define svcGetSystemTick() atomic_fetch_add(&ticks,1)
#define LightEvent_Init(e,mode) assert(!sem_init(e,0,0))
#define LightEvent_Wait(e) assert(!sem_wait(e))
#define LightEvent_Signal(e) assert(!sem_post(e))
enum { CAP=8192, MODEL_PARTS=128, OSK_MAT_VERTEX_ALPHA=1 };
typedef struct { float xyz[3]; u8 rgba[4]; } WorldVertex96;
typedef struct { s16 xyz[4]; u8 rgba[4]; } Short112;
typedef struct { WorldVertex96 v[CAP]; float uv[CAP][2]; } ModelFrame;
typedef struct { unsigned vertex_stride; float pos_scale[3],pos_bias[3]; } OskMeshHeader;
typedef struct { unsigned flags; float uv_scale[2],uv_offset[2]; } OskMaterial;
static bool uv169;
""" + uv + r"""
#define OSK_CTR 1
#include "vertices156.h"
#define light_model135 light95_model
static void reference(const Span156 *span,ModelFrame *b,const float *dir) {
    const OskMeshHeader *h=span->h;
    const OskMaterial *mat=span->mat;
    const u8 *src=span->src;
    unsigned nv=span->offset;
    const float *w=span->world;
    struct { unsigned vertex_count; } sub={span->count}, *s=&sub;
    struct { bool local; float scale169; } slot={false,span->scale}, *c=&slot;
    bool moved=false,light_same=false,positions=true,compact130=false,lighting135=false;
    float sun[3];
    for (int k=0;k<3;k++)
        sun[k]=(w[k]*dir[0]+w[k+4]*dir[1]+w[k+8]*dir[2])/127.f;
""" + scalar + r"""
}
static ModelFrame actual,expected;
static u16 raw[CAP*16];
static unsigned seed=156;
static unsigned random156(void){seed=1664525u*seed+1013904223u;return seed>>8;}
static sem_t start,finish;
static float dir[]={.25f,-.5f,.77f};
enum { RUNS=2000 };
static void *build(void *arg) {
    (void)arg;
    for(unsigned i=0;i<RUNS;i++){
        LightEvent_Wait(&start);
        if(work156.count)dispatch156(&actual,dir);
        else LightEvent_Signal(&work156.ready);
        LightEvent_Signal(&finish);
    }
    return NULL;
}
int main(void){
    (void)read168; (void)cell168; (void)skins168; (void)lit168;
    static u8 probes[32*32*32*3];
    for(unsigned i=0;i<sizeof probes;i++)probes[i]=i%81;
    grid168=(Probe168){1,0,{-8192,-8192,-8192},{32,32,32},512,0};
    pthread_t worker;
    LightEvent_Init(&start,0);
    LightEvent_Init(&finish,0);
    assert(!pthread_create(&worker,NULL,build,NULL));
    for(unsigned i=0;i<CAP*16;i++)raw[i]=random156();
    unsigned total=0;
    for(unsigned frame=0;frame<RUNS;frame++){
        rgb168=frame%2?probes:NULL;
        uv169=(frame&2)!=0;
        reset156();
        OskMeshHeader h={20+4*(frame%4),{.125f,.2f,.032f},{1,-8,3}};
        OskMaterial mat={frame%2,{.25f,-.625f},{.0625f,.25f}};
        float w[12];
        for(unsigned i=0;i<12;i++)w[i]=((int)(random156()%1000)-500)*.003f;
        memset(&actual,0xa5,sizeof actual);
        memset(&expected,0xa5,sizeof expected);
        unsigned offset=random156()%97;
        unsigned limit=frame%9?CAP:0;
        while(offset<limit){
            unsigned n=1+random156()%CHUNK156;
            if(n>limit-offset)n=limit-offset;
            Span156 *p=work156.spans+work156.count++;
            assert(work156.count<=MAX156);
            const u8 *src=(u8 *)raw+offset*h.vertex_stride;
            *p=(Span156){&h,&mat,w,src,offset,n,scale169(src,n,h.vertex_stride,&mat)};
            reference(p,&expected,dir);
            for(unsigned j=0;j<n;j++)for(unsigned k=0;k<2;k++){
                float exact=model_uv(((const u16 *)(src+j*h.vertex_stride))[6+k])*mat.uv_scale[k]+mat.uv_offset[k];
                if(k)exact=1.f-exact;
                if(uv169 && p->scale!=1.f){
                    s16 q;
                    memcpy(&q,(u8 *)expected.uv+8*(offset+j)+2*k,2);
                    assert(fabsf(q/p->scale-exact)<=.501f/p->scale);
                }else assert(expected.uv[offset+j][k]==exact);
            }
            offset+=n+random156()%33;
            total+=n;
        }
        LightEvent_Signal(&start);
        if(frame%3==0)sched_yield();
        help156();
        LightEvent_Wait(&finish);
        assert(work156.mainVertices+work156.workerVertices==total);
        assert(!memcmp(&actual,&expected,sizeof actual));
        assert(!sem_destroy(&work156.ready) && !sem_destroy(&work156.done));
    }
    assert(!pthread_join(worker,NULL));
    assert(work156.mainVertices && work156.workerVertices);
    printf("PASS: %u frames, identical positions, RGBA and UV, main %u worker %u\n",
        RUNS,work156.mainVertices,work156.workerVertices);
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-I", str(root), "-O2", "-Wall", "-Werror", "-pthread",
                    "-fsanitize=address,undefined", "-x", "c", "-", "-lm", "-o", "check"],
                   cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True, timeout=90)
