"""Compare deferred horizon card compaction to immediate LOD filtering."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).parent.resolve()
src = r"""
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
enum { HZ_BATCH=512 };
typedef struct {float x,y,radius; bool tree;} HzRef;
static HzRef hz_refs[HZ_BATCH];
static struct HzBridge {float z; unsigned last;} hz_bridge[HZ_BATCH];
static bool hz_blend,joined,hidden[HZ_BATCH];
static unsigned lod_to3d,lod_to2d,lod_matched,lod_fallback,epoch=12;
static int hz_trees,hz_buildings,hz_quads[4*HZ_BATCH],hz_uv[16*HZ_BATCH];
static void join149(void){assert(!joined);joined=true;}
static bool lod_present(float x,float y,float z,float r){
    assert(joined && x==y && z==x && r==x+1);
    return hidden[(int)x];
}
#include "cards161.h"
static unsigned seed=161;
static unsigned rnd(void){seed=1664525u*seed+1013904223u;return seed>>8;}
int main(void){
    for (unsigned trial=0; trial<10000; trial++){
        joined=false;
        hz_trees=hz_buildings=0;
        hz_blend=trial&1;
        int stride=hz_blend?16:8;
        int count=trial%5==0?HZ_BATCH:rnd()%(HZ_BATCH+1);
        int front=0,want=0,large=0,trees=0,expected[HZ_BATCH];
        for(int i=0;i<count;i++){
            bool back=trial%7==0?true:trial%7==1?false:rnd()&1;
            hidden[i]=trial%11==0?true:trial%11==1?false:rnd()&1;
            hz_refs[i]=(HzRef){i,i,i+1,rnd()&1};
            hz_bridge[i]=(struct HzBridge){i,0};
            int slot=back?HZ_BATCH-1-(i-front):front++;
            pending161[i]=(Card161){i,slot,i+1,100,back};
            for(int j=0;j<4;j++) hz_quads[4*slot+j]=4*i+j;
            for(int j=0;j<stride;j++) hz_uv[stride*slot+j]=stride*i+j;
            if(hidden[i]) continue;
            int dst=back?HZ_BATCH-1-(want-large):large++;
            expected[dst]=i;
            trees+=hz_refs[i].tree;
            want++;
        }
        resolve161(&count,&front);
        assert(joined && count==want && front==large && trees==hz_trees && hz_buildings==want-trees);
        for(int i=0;i<HZ_BATCH;i++){
            if(i>=front && i<HZ_BATCH-(count-front))continue;
            for(int j=0;j<4;j++)assert(hz_quads[4*i+j]==4*expected[i]+j);
            for(int j=0;j<stride;j++)assert(hz_uv[stride*i+j]==stride*expected[i]+j);
        }
    }
    assert(!early161 && moves161 && lists161==10000);
    printf("PASS: %u lists, %u candidates, %u moved, identical order and UVs\n",lists161,cards161,moves161);
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-I", root, "-O2", "-Wall", "-Werror", "-fsanitize=address,undefined",
                    "-fno-sanitize-recover=all", "-x", "c", "-", "-o", "check"],
                   cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
