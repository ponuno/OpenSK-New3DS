"""Exercise the CTR terrain texture cache against shuffled synthetic land55 data."""
from pathlib import Path
import subprocess
import tempfile

land = Path(__file__).with_name("land_gpu.h").read_text()
src = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint32_t u32;
typedef uint64_t u64;
typedef int16_t s16;
typedef uint8_t u8;
typedef struct { u8 *data; unsigned maxLevel; } C3D_Tex;
u32 __ctru_heap_size=77u<<20;
static unsigned epoch,read_errors,flags109;
static unsigned space181;
static unsigned linearSpaceFree(void){return space181;}
static void *linearAlloc(unsigned n){assert(n==32768);space181-=n;return malloc(n);}
static void linearFree(void *p){assert(p);space181+=32768;free(p);}
enum { ETC109=1, GPU_LINEAR=1, GPU_REPEAT=1, GPU_ETC1=1, GPU_RGB565=2 };
#define SYSCLOCK_ARM11 268123480
#define OSK_LOGI(...) ((void)0)
#define C3D_TexInitMipmap(t,...) (((t)->data=malloc(32768))!=NULL)
#define C3D_TexCalcMaxLevel(...) 4
#define C3D_TexSetFilterMipmap(...)
#define C3D_TexSetLodBias(...)
#define C3D_TexSetFilter(...)
#define C3D_TexSetWrap(...)
#define C3D_TexFlush(...)
#define filter565(t) ((void)0)
#define map_size96(t) 10912
static u64 svcGetSystemTick(void){static u64 ticks;return ++ticks;}
""" + land[land.index("enum { BAKED_LIMIT"):land.index("static u64 layers109")] + \
    land[land.index("static int land_slot"):land.index("static bool load_maps")].replace(
        "sdmc:/3ds/OpenSK/land55.bin", "land.bin") + r"""
int main(void) {
    FILE *f=fopen("land.bin","wb");
    u32 count=120;
    fwrite(&count,4,1,f);
    for(unsigned i=0;i<120;i++){
        unsigned id=i*37%120,q=id%4;
        s16 xy[2]={3+(int)(id/4%5),(int)(id/20)-14};
        u8 data[RAW155];
        memset(data,id,sizeof data);
        fwrite(xy,2,2,f);fwrite(&q,4,1,f);fwrite(data,1,sizeof data,f);
    }
    assert(!fclose(f) && load_baked() && land155);
    for(unsigned pass=0;pass<2;pass++){
        for(unsigned i=0;i<1200;i++){
            if(!(i%30))epoch++;
            unsigned id=i%120;
            int slot=baked_texture96(id);
            assert(slot>=0 && baked_texture96(id)==slot);
            for(unsigned k=0;k<RAW155;k++)assert(baked[slot].data[k]==id);
        }
        if(!pass){
            assert(cost155.ram==1200 && !cost155.reads && !baked_file);
            trim178(72);
            assert(slots178==72);
            for(unsigned i=0;i<1200;i++){
                if(!(i%30))epoch++;
                unsigned id=i%120;
                int slot=baked_texture96(id);
                assert(slot>=0);
                for(unsigned k=0;k<RAW155;k++)assert(baked[slot].data[k]==id);
            }
            assert(!cost155.reads && cost155.ram==2400);
            space181=6u<<20;
            trim178(28);
            assert(count181==44 && slots178==28);
            for(unsigned i=0;i<1200;i++){
                if(!(i%30))epoch++;
                unsigned id=i%120;
                int slot=baked_texture96(id);
                assert(slot>=0);
                for(unsigned k=0;k<RAW155;k++)assert(baked[slot].data[k]==id);
            }
            assert(hits181 && !cost155.reads);
            space181=2u<<20;
            release181(3u<<20);
            assert(count181==12 && space181==(3u<<20));
            release181(0);
            space181=0;
            for(unsigned keep=16;keep;keep/=2){
                trim178(keep);
                assert(slots178==keep);
                for(unsigned i=0;i<450;i++){
                    if(!(i%20))epoch++;
                    unsigned id=rand()%120;
                    int slot=baked_texture96(id);
                    assert(slot>=0);
                    for(unsigned k=0;k<RAW155;k++)assert(baked[slot].data[k]==id);
                }
            }
            assert(cost155.reads>0);
            trim178(0);
            assert(!land155 && !slots178);
            cost155.reads=0;
            for(unsigned i=0;i<BAKED_LIMIT;i++)baked_key[i]=0;
        }
    }
    assert(!read_errors && cost155.reads==1200 && baked_file);
    fclose(baked_file);
    baked_file=NULL;
    /* Pressure before the GPU cache is populated, followed by alternating
       views and finally complete eviction of the ordinary heap copy. */
    memset(baked_key,0,sizeof baked_key);
    f=fopen("land.bin","rb");
    assert(f && preload155(f));
    fclose(f);
    space181=7u<<20;
    trim178(28);
    assert(count181==92);
    for(unsigned i=0;i<2400;i++){
        if(i==1200)trim178(0);
        if(!(i%30))epoch++;
        unsigned id=(i/30%4)*30+(i*17)%30;
        int slot=baked_texture96(id);
        assert(slot>=0);
        for(unsigned k=0;k<RAW155;k++)assert(baked[slot].data[k]==id);
    }
    assert(!baked_file && !land155 && count181==72);
    release181(0);
    assert(space181==(7u<<20));
    f=fopen("land.bin","rb");
    __ctru_heap_size=64u<<20;
    assert(!preload155(f) && !land155);
    fclose(f);
    __ctru_heap_size=77u<<20;
    f=tmpfile();
    assert(f && !preload155(f) && !land155);
    fclose(f);
    for(unsigned i=0;i<BAKED_LIMIT;i++)free(baked[i].data);
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-O1", "-fsanitize=address,undefined", "-x", "c", "-", "-o", "check"],
                   cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
print("PASS: shuffled LAND, 3600 RAM loads, linear reserve, partial eviction, 1200 file loads, low heap and short read")
