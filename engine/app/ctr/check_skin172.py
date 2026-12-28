"""Compare shared CPU poses with serial execution, including LOD source remaps."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parent
dyn = (root/"dynamic92.h").read_text()
src = r"""
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sched.h>
#include "skin95.h"
static pthread_t helper;
static void (*job)(void*);
static void *run(void *arg) {job(arg); return NULL;}
static void ctr_geometry149_start(void (*fn)(void*),void *arg) {
    job=fn;
    assert(!pthread_create(&helper,NULL,run,arg));
}
static void ctr_geometry149_join(void) {assert(!pthread_join(helper,NULL));}
static unsigned skin_rigid;
static float skin_weight93[256];
typedef struct {float w,z,y,x;} C3D_FVec;
#define FVec4_New(x,y,z,w) ((C3D_FVec){w,z,y,x})
""" + dyn[dyn.index("static void fold172"):dyn.index("/* actor.c emits the same sort depth")] + r"""
enum { N=9000 };
static OskMeshHeader mesh={.vertex_stride=32,.pos_scale={.2f,.3f,.6f},.pos_bias={3,4,5}};
static _Alignas(16) u8 data[N][32];
static Skin95Ref refs[N];
static float serial[N][3],actual[N][3];
static unsigned seed=129,expected;
static unsigned rand172(unsigned n){seed=seed*1664525u+1013904223u;return (seed>>8)%n;}
enum { JOBS=270, PACK=48 };
static float bones[64*12],world[12],eye[3],packed[JOBS][PACK][3];
static u8 remap[30],extra[JOBS][PACK][4];
static C3D_FVec matrices[JOBS][90],reference[JOBS][90];
static unsigned jobs;
static void publish(unsigned i){
    unsigned pal=1+i%30;
    Job173 task={matrices[i],bones,world,eye,i%2?remap:NULL,data[i],&mesh,
                 i%2?refs+i:NULL,packed[i],i%2?NULL:extra[i],pal,i%3?PACK:0};
    queue173(&task);
    for(unsigned j=0;j<pal;j++){
        float *b=bones+12*(i%2?remap[j]:j),comb[12];
        for(unsigned r=0;r<3;r++)for(unsigned k=0;k<4;k++)
            comb[r*4+k]=world[r*4]*b[k]+world[r*4+1]*b[k+4]+world[r*4+2]*b[k+8]+
                (k==3?world[r*4+3]-eye[r]:0.f);
        for(unsigned r=0;r<3;r++){
            float *p=comb+4*r,*s=mesh.pos_scale,*t=mesh.pos_bias;
            reference[i][j*3+r]=FVec4_New(p[0]*s[0],p[1]*s[1],p[2]*s[2],
                                           p[3]+p[0]*t[0]+p[1]*t[1]+p[2]*t[2]);
        }
    }
}
static void verify(unsigned i){
    unsigned pal=1+i%30;
    assert(!memcmp(reference[i],matrices[i],pal*3*sizeof(C3D_FVec)));
    for(unsigned j=0;j<PACK;j++){
        u8 *dst=(u8 *)packed[i][j];
        if(i%3==0){for(int k=0;k<12;k++)assert(dst[k]==0x55);continue;}
        Skin95Ref *r=refs+i+j;
        const u8 *src=data[i+(i%2?r->source:j)];
        assert(!memcmp(dst,src,8));
        if(i%2){
            assert(dst[8]==3*r->bone[0] && dst[9]==3*r->bone[!!r->weight[1]]);
            assert(!memcmp(dst+10,r->weight,2));
        }else for(int k=0;k<4;k++){
            u8 *pair=k<2?dst+8:extra[i][j];
            assert(pair[k%2]==(src[24+k]<pal?3*src[24+k]:0) && pair[2+k%2]==src[28+k]);
        }
    }
}
static void *produce(void *arg) {
    unsigned frame=*(unsigned *)arg;
    unsigned submitted=0;
    for(unsigned at=0;at<N;){
        if(submitted<jobs)publish(submitted++);
        unsigned n=1+rand172(frame%4?1400:230);
        if(n>N-at)n=N-at;
        const Skin95Ref *r=rand172(2)?refs+at:NULL;
        float rows[64][12];
        unsigned pal=32+rand172(33);
        for(unsigned j=0;j<pal;j++)for(unsigned k=0;k<12;k++)rows[j][k]=(float)rand172(900)/360.f;
        fold172(&mesh,rows,pal);
        const u8 *src=r?data[0]:data[at];
        expected+=skin_positions93(serial+at,src,n,&mesh,rows,pal,r);
        if(!queue172(actual+at,src,n,&mesh,rows,pal,r))
            skin_rigid+=skin_positions93(actual+at,src,n,&mesh,rows,pal,r);
        memset(rows,0,sizeof rows);
        at+=n;
    }
    while(submitted<jobs)publish(submitted++);
    if(work172.active)consume172(&work172.core2);
    return NULL;
}
int main(void){
    for(unsigned i=0;i<256;i++)skin_weight93[i]=i*(1.f/255.f);
    for(unsigned i=0;i<N;i++){
        for(unsigned k=0;k<32;k++)data[i][k]=rand172(256);
        for(unsigned k=24;k<28;k++)data[i][k]%=65;
        if(i%4==0)data[i][28]=255;
        refs[i]=(Skin95Ref){rand172(N-JOBS),{rand172(32),rand172(32)},{0,rand172(2)?0:127}};
    }
    for(unsigned frame=0;frame<1000;frame++){
        memset(actual,0xff,sizeof actual);
        begin172(frame%5!=0);
        jobs=work172.active?(frame%11?64:JOBS):0;
        memset(packed,0x55,jobs*sizeof *packed);
        for(int i=0;i<64*12;i++)bones[i]=((int)rand172(4000)-2000)/70.f;
        for(int i=0;i<12;i++)world[i]=rand172(1000)/30.f;
        for(int i=0;i<3;i++)eye[i]=rand172(65536);
        for(int i=0;i<30;i++)remap[i]=rand172(64);
        pthread_t producer;
        assert(!pthread_create(&producer,NULL,produce,&frame));
        if(frame%5>1){
            while(!atomic_load(&work172.ready))sched_yield();
            assist172();
        }
        assert(!pthread_join(producer,NULL));
        assist172();
        join172();
        for(unsigned i=0;i<jobs;i++)verify(i);
        assert(skin_rigid==expected && !memcmp(serial,actual,sizeof actual));
    }
    assert(work172.overflow && work172.core3.vertices && work172.core2.vertices);
    assert(work172.core3.palettes && work172.core2.palettes);
    printf("PASS palettes %u/%u packed %u/%u\n",work172.core2.palettes,work172.core3.palettes,
        work172.core2.packed,work172.core3.packed);
    printf("PASS 9000000 positions, core2 %u core3 %u fallback %u\n",
        work172.core2.vertices,work172.core3.vertices,work172.overflow);
}
"""
with tempfile.TemporaryDirectory() as work:
    sanitizer = "thread" if "--tsan" in sys.argv else "address,undefined"
    subprocess.run(["cc","-O2","-pthread","-Wall","-Werror","-I",str(root),
                    "-I",str(root.parents[2]/"shared/include"),"-fsanitize="+sanitizer,
                    "-x","c","-","-o","check"],cwd=work,input=src,text=True,check=True)
    subprocess.run(["./check"],cwd=work,check=True,timeout=90)
