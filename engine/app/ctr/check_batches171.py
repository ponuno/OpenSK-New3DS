"""Replay the CTR packet loop against independently emitted visible triangles."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent
land = (root/"land_gpu.h").read_text()
packet = land[land.index("typedef struct {\n    u64 visible;"):land.index("static CachedPart cache[1024]")]
loop = land[land.index("        unsigned words=(len+64*"):land.index("        if (!f->interior && d->world) lod_record")]
src = r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef uint64_t u64;
typedef uint32_t u32;
typedef uint16_t u16;
typedef unsigned char ClipBox;
enum { MODEL_PARTS=640, GROUP_INDICES=96, CAP=450000 };
""" + packet + r"""
#include "batches171.h"
static struct {u16 indices[2][CAP];} buf,*b=&buf;
static CachedPart cache[12];
static ClipBox boxes[12][600];
static u16 source[12][52000],expected[CAP];
static unsigned seed=42,bank,clip_saved;
static unsigned rnd(unsigned n){ seed=seed*1664525u+1013904223u; return (seed>>8)%n; }
static bool box_visible(ClipBox *p,unsigned mask){return (*p & mask)!=0;}
static void rebase_indices(u16 *dst,const u16 *in,unsigned n,unsigned delta){
    for(unsigned i=0;i<n;i++)dst[i]=in[i]+delta;
}
int main(void){
    assert(city171(0x1a26f) && city171(0x1691d) && city171(0x16bb4));
    assert(city171(0x16d71) && city171(0x37edf) && !city171(0x3c) && !city171(0));
    u64 bits[WORDS171]={1,2,3,4,5,6,7,8};
    Packet p={1,0,49152,0,0,96,0};
    save171(0,12,bits,WORDS171);
    assert(match171(&p,0,12,0,49152,0,bits,WORDS171));
    save171(0,12+MASKS171,bits,WORDS171);
    assert(!match171(&p,0,12,0,49152,0,bits,WORDS171));
    for(unsigned i=0;i<12;i++){
        cache[i].box=boxes[i];
        for(unsigned j=0;j<52000;j++) source[i][j]=rnd(3200);
        for(unsigned j=0;j<600;j++) boxes[i][j]=rnd(2);
    }
    unsigned long long tested=0;
    for(unsigned mode=0;mode<2;mode++){
        bool batches171=mode;
        generation[0]++; generation[1]++;
        for(unsigned frame=0;frame<3000;frame++){
            bank^=1;
            bool stable=frame%50<8;
            if(tail[bank]+130000>CAP || (!stable && !rnd(100))){
                generation[bank]++;
                tail[bank]=0;
            }
            struct {unsigned start,end;} batch={tail[bank],tail[bank]},*g=&batch;
            unsigned nb=1,total=0;
            for(unsigned i=0;i<12;i++){
                struct {unsigned slot;} item={i},*choice=&item;
                CachedPart *c=cache+i;
                if(!stable && !rnd(16))continue;
                unsigned len=i==9?49152:i==10?6210:i==11?(!stable && !rnd(12)?51000:666):3*(110+i);
                struct {unsigned index_first;} range={stable || rnd(15)?0:3};
                const u16 *idx=source[i]+range.index_first;
                unsigned delta=i*4000+(!stable && !rnd(13)?3:0);
                bool clip=stable || rnd(13)!=0;
                unsigned mask=stable || rnd(19)?1:0;
                if(!stable && !rnd(6)) boxes[i][rnd((len+95)/96)]^=1;
                if(i==9 && frame%50==6)boxes[i][511]^=1;
                for(unsigned j=0;j<len;j++)
                    if(!clip || (boxes[i][j/96]&mask))expected[total++]=idx[j]+delta;
""" + loop + r"""
            }
            if(batches171)finish171();
            assert(tail[bank]<=CAP && g->end-g->start==total);
            assert(!memcmp(expected,b->indices[bank]+g->start,2*total));
            tested+=total;
        }
    }
    assert(runs171.merged && runs171.relocated && runs171.large);
    printf("PASS %llu indices, %u merged hits, %u relocated spans, %u large hits\n",
           tested,runs171.merged,runs171.relocated,runs171.large);
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc","-O2","-I",str(root),"-fsanitize=address,undefined","-x","c","-","-o","check"],
                   input=src,text=True,cwd=work,check=True)
    subprocess.run(["./check"],cwd=work,check=True,timeout=90)
