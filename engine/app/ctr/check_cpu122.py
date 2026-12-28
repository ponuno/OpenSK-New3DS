"""Exercise the CTR fast paths against the original search and ordering rules."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent
land = (root / "land_gpu.h").read_text()
skin = (root / "dynamic92.h").read_text()
quest = (root / "../../quest/quest_ai.c").read_text()

def section(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]

src = r"""
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef struct {u32 space; s16 gx,gy;} AiTrigCell;
typedef struct {u32 ntrig_grid; AiTrigCell trig_grid[128];} OskQuestSys;
#define OSK_CTR 1
typedef struct {unsigned key; float score;} ModelChoice;
typedef struct {u32 world,cell;} OskRecDoor;
#define OSK_ARRAY_COUNT(a) (sizeof(a)/sizeof((a)[0]))
#define MAX_MAPS 9215
static struct {unsigned stamp;} maps[MAX_MAPS+1];
static unsigned epoch=50;
static bool sort120;
bool routing122=true;
unsigned queries122,visited122;
""" + section(land,"static unsigned sorted120","// ARM11 parallel") + section(
    land,"static u32 loaded121","static bool evict_map96") + section(
    quest,"static const OskRecDoor *indexed122","#endif") + section(
    skin,"static unsigned bucket119","static unsigned skin_copied96") + section(
    quest,"static int tcell_cmp","static void trig_grid_build") + section(
    quest,"static u32 trig_grid_find","static int trig_in_find") + section(
    skin,"static struct {const float *bone,*world;","static bool dyn_skin_item") + r"""
static bool attributes119,matrices132;
static void transform(float out[][12],const float *bones,const float *w,
                      unsigned pal,const unsigned char *base,int reduced) {
    struct {unsigned offset;} range={0},*lod=reduced?&range:NULL;
    struct {struct {float cam_pos[3];} view;} frame={{{22,54,31}}},*f=&frame;
    float (*comb)[12]=out;
""" + section(skin,"for (unsigned j = 0; j < pal; j++) {\n        const float *b = bones","    if (gpu && !refs && dyn_skin_nv") + r"""
}
int main(void) {
    float bones[64*12],world[2][12],ref[64][12],cached[64][12];
    unsigned char remap[64];
    for (unsigned k=0;k<64*12;k++) bones[k]=(int)(rand()%2000)-1000;
    for (unsigned k=0;k<64;k++) remap[k]=rand()%64;
    for (unsigned k=0;k<12;k++) world[0][k]=k,world[1][k]=12-k;
    for (int j=0;j<20;j++) {
        attributes119=false;
        transform(ref,bones,world[(j/4)%2],64,remap,j%2);
        attributes119=true;
        transform(cached,bones,world[(j/4)%2],64,remap,j%2);
        assert(!memcmp(ref,cached,sizeof ref));
        memset(cached,0,sizeof cached);
    }
    assert(reused119);
    matrices132=true;
    float copy[64*12];
    memcpy(copy,bones,sizeof copy);
    memset(bones119,0,sizeof bones119);
    transform(ref,bones,world[0],64,remap,0);
    transform(cached,copy,world[0],64,remap,0);
    assert(hits132 && !memcmp(ref,cached,sizeof ref));
    float changed[12];
    memcpy(changed,bones,sizeof changed);
    changed[9]+=1;
    transform(ref,bones,world[0],1,remap,0);
    transform(cached,changed,world[0],1,remap,0);
    assert(memcmp(ref,cached,sizeof ref[0]));
    OskQuestSys grid={.ntrig_grid=128}, empty={0};
    for (unsigned j=0;j<128;j++) grid.trig_grid[j]=(AiTrigCell){j/32,(int)(j%32)/4-4,-32768};
    for (unsigned j=0;j<10000;j++) {
        u32 space=rand()%6,x=rand()%16-8,a,b;
        const OskQuestSys *qs=j%7?&grid:&empty;
        routing122=false;
        unsigned count=trig_grid_find(qs,space,x,-32768,&a);
        routing122=true;
        for (int n=0;n<2;n++) {
            assert(trig_grid_find(qs,space,x,-32768,&b)==count);
            assert(a==b);
        }
    }
    assert(range_hits122>=10000);
    ModelChoice rows[2048], *a[2048], *b[2048];
    for (unsigned n=0;n<=2048;n+=16) {
        for (unsigned i=0;i<n;i++) {
            rows[i].key=i%3 ? rand()%((MAX_MAPS+1)*512) : 4194303;
            if (n%32 && i%7==0) rows[i].key|=1u<<24;
            if (i%5==0) rows[i].key|=1u<<23; /* interior decal pass */
            a[i]=b[i]=rows+i;
        }
        sort120=false; order_parts(a,n,true);
        sort120=true; order_parts(b,n,true);
        assert(!memcmp(a,b,n*sizeof *a));
        for (unsigned i=1;i<n;i++) assert(a[i-1]->key<=a[i]->key);
    }
    for (unsigned t=0;t<200;t++) {
        memset(loaded121,0,sizeof loaded121);
        unsigned old=0;
        for (unsigned i=1;i<=MAX_MAPS;i++) {
            if (rand()%13) continue;
            loaded121[i>>5]|=1u<<(i&31);
            unsigned stamp=maps[i].stamp=t<2?49:rand()%51;
            if (stamp!=epoch && ((t&1)||stamp!=epoch-1) &&
                (!old || stamp<maps[old].stamp)) old=i;
        }
        assert(victim121(t&1)==old);
    }
    static OskRecDoor doors[16384];
    for (unsigned i=0;i<16384;i++) doors[i]=(OskRecDoor){rand()%100,i%2?rand()%3072:0};
    assert(!index_doors122(doors,16385));
    assert(index_doors122(doors,16384));
    for (unsigned j=0;j<1024;j++) {
        unsigned i=heads122[j]-1u;
        for (unsigned k=0;k<16384;k++) if (bucket122(doors[k].world,doors[k].cell)==j) {
            assert(i==k);
            i=next122[k]-1u;
        }
        assert(i>=16384);
    }
    for (unsigned i=0;i<100000;i++) assert(bucket119(rand(),rand())<512);
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "cpu122"
    subprocess.run(["cc", "-O2", "-no-pie", "-fsanitize=address,undefined",
                    "-x", "c", "-", "-o", exe], input=src, text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS: bone transforms, skin hash bounds, stable material order, protected texture eviction, door chains, trigger ranges")
