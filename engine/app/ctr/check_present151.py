"""Exercise the actual GSP hooks with synthetic VBlank and swap sequences."""
from pathlib import Path
import subprocess
import tempfile

header = Path(__file__).with_name("fg151.h").read_text()
source = r"""
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdatomic.h>
#include <math.h>
typedef unsigned char u8;
typedef unsigned u32, GSPGPU_Event, LightLock;
typedef void (*ThreadFunc)(void *);
enum {GFX_TOP=0,GSPGPU_EVENT_VBlank0=1};
static bool pending, right=true;
static unsigned calls;
static int front_bank=-1,next_bank;
static const void *front,*next;
static bool gspIsPresentPending(unsigned s){ assert(!s); return pending; }
static bool gspHasGpuRight(void){return right;}
static void LightLock_Lock(LightLock *l){assert(*l==1);*l=0;}
static void LightLock_Unlock(LightLock *l){assert(!*l);*l=1;}
static void tick(void *arg){assert(arg==&calls);calls++;}
static ThreadFunc cb;
static void *arg;
void __real_gspSetEventCallback(GSPGPU_Event e,ThreadFunc f,void *a,bool once){
    assert(e==1 && !once);cb=f;arg=a;
}
bool __real_gspPresentBuffer(unsigned s,unsigned bank,const void *a,const void *b,u32 stride,u32 mode){
    assert(!s && bank<2 && stride==720 && mode==17 && a==b);
    if(front_bank>=0) assert(bank!=(unsigned)front_bank);
    next_bank=bank;
    bool old=pending;next=a;pending=true;return old;
}
static struct {unsigned attempts,busy,third;} fg151;
static u8 image[5];
static unsigned available;
static unsigned linearSpaceFree(void){return available;}
static u8 *linearMemAlign(unsigned n,unsigned align){assert(n==576000 && align==128);return image+4;}
#define GSPGPU_FlushDataCache(p,n) ((void)0)
""" + header[header.index("static struct {\n    u8 *image"):header.index("static void cancel151")] + \
    header[header.index("static bool cadence153"):header.index("static bool prepare151")] + \
    header[header.index("static unsigned reserve153"):]+ r"""
int main(void){
    float avg=0;
    for(unsigned i=0;i<120;i++) assert(!cadence153(&avg,16.7f));
    assert(!cadence153(&avg,100) && avg==0);
    for(unsigned i=0;i<120;i++) assert(cadence153(&avg,(i&1)?22:44));
    assert(!cadence153(&avg,10));
    lcd151.image[0]=image+2;
    lcd151.image[1]=image+3;
    lcd151.held=3;
    assert(!reserve153() && fg151.busy==1);
    available=5*1024*1024;
    assert(reserve153()==3 && lcd151.held==7);
    assert(!reserve153());
    lcd151.held=0;
    __wrap_gspSetEventCallback(1,tick,&calls,false);
    unsigned rng=56789;
    for(unsigned i=0;i<100000;i++){
        rng=rng*1664525u+1013904223u;
        right=(rng&256)!=0;
        lcd151.allow=(rng&1024)!=0;
        if(rng&8){
            fg151.attempts++;
            unsigned s=lcd151.allow?reserve153():0;
            if(s){
                assert(front!=lcd151.image[s-1]);
                assert(!pending || next!=lcd151.image[s-1]);
                lcd151.submit=s;
            }
            __wrap_gspPresentBuffer(0,i&1,image+(i&1),image+(i&1),720,17);
        }
        if(pending && (rng&2)){
            front=next;pending=false;
            if(lcd151.alternate) front_bank=next_bank;
        }
        cb(arg);
        for(unsigned j=0;j<3;j++)
            if(front==image+2+j || (pending && next==image+2+j))
                assert(lcd151.held&(1u<<j));
    }
    assert(calls==100000 && lcd151.acks && lcd151.extras && lcd151.replaced);
    assert(lcd151.lostExtra && lcd151.gaps[0] && lcd151.gaps[1] && lcd151.gaps[2]);
    assert(fg151.third>1);
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-std=c11", "-Wall", "-Werror", "-fsanitize=address,undefined",
                    "-x", "c", "-", "-lm", "-o", "check"], cwd=work, input=source, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
print("PASS: 100000 synthetic GSP events, pending and displayed predictions protected")
