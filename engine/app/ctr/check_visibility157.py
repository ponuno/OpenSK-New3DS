"""Compare CTR cluster bounds against a full scan and exercise preload limits."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).parent
clusters = (root / "clusters.h").read_text()
land = (root / "land_gpu.h").read_text()
src = r"""
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef uint64_t u64;
typedef uint16_t u16;
typedef uint8_t u8;
typedef struct {float xyz[3]; u8 rgba[4];} WorldVertex96;
typedef struct {float corner[2][3];} ClipBox;
enum { GROUP_INDICES=96 };
""" + clusters[clusters.index("static unsigned groups157"):clusters.index("static OskMeshLodRange detail_range")] + r"""
enum { OSK_PASS_OPAQUE, OSK_PASS_ALPHA_TEST, OSK_VF_STATIC, OSK_VF_STATIC_NM, OSK_MESH_MAGIC };
typedef struct {unsigned magic,submesh_count,vertex_format,submesh_offset,material_offset,material_count;} OskMeshHeader;
typedef struct {unsigned material;} OskSubmesh;
typedef struct {u64 diffuse_key;} OskMaterial;
typedef struct {uintptr_t mesh; unsigned lod,bones,particles,pass,submesh;} OskDrawItem;
typedef struct {struct {unsigned count; OskDrawItem *items;} draws;} OskAppFrame;
static struct {struct {int data;} tex;unsigned stamp;} maps[257];
static unsigned reads,map_read_limit=24,resident_bytes,epoch=12,warm157,bytes157,space;
static u8 pending157[257];
static u64 readTicks157;
static unsigned linearSpaceFree(void){return space;}
static unsigned map_budget110(void){return 4u<<20;}
static unsigned ctr_sky_map(u64 k){assert(k<257);return k;}
static unsigned lookup_map_mode117(unsigned id,bool speculative){
    assert(speculative && !maps[id].tex.data && reads<map_read_limit);
    reads++;
    maps[id].tex.data=1;
    return id;
}
#define map_size96(t) 1024
static u64 svcGetSystemTick(void){static u64 t;return ++t;}
""" + land[land.index("static void warm_outside157"):land.index('#include "precip93.h"')] + r"""
static unsigned seed=157;
static unsigned rnd(void){seed=seed*1664525u+1013904223u;return seed>>8;}
int main(void){
    static WorldVertex96 v[65536];
    for(unsigned i=0;i<65536;i++)
        for(unsigned k=0;k<3;k++)v[i].xyz[k]=(int)(rnd()%65536)-32768;
    for(unsigned trial=0;trial<10000;trial++){
        u16 idx[480];
        unsigned n=1+rnd()%480;
        for(unsigned i=0;i<n;i++)
            idx[i]=trial%3==0?rnd()%24:trial%3==1?31+32*(rnd()%2048):rnd();
        ClipBox out[5],ref[5];
        build_boxes(out,v,idx,n);
        for(unsigned i=0;i<n;i++){
            ClipBox *b=ref+i/96;
            for(unsigned k=0;k<3;k++){
                float x=v[idx[i]].xyz[k];
                if(i%96==0 || x<b->corner[0][k])b->corner[0][k]=x;
                if(i%96==0 || x>b->corner[1][k])b->corner[1][k]=x;
            }
        }
        assert(!memcmp(out,ref,((n+95)/96)*sizeof *ref));
    }
    struct Mesh {OskMeshHeader h;OskSubmesh sub[256];OskMaterial mat[256];} mesh={0};
    mesh.h=(OskMeshHeader){OSK_MESH_MAGIC,256,OSK_VF_STATIC,
        (u8 *)mesh.sub-(u8 *)&mesh,(u8 *)mesh.mat-(u8 *)&mesh,256};
    OskDrawItem items[256]={0};
    OskAppFrame frame={{256,items}};
    for(unsigned i=0;i<256;i++){
        items[i].mesh=(uintptr_t)&mesh;
        items[i].submesh=mesh.sub[i].material=i;
        mesh.mat[i].diffuse_key=i+1;
        items[i].bones=i<128;
    }
    unsigned next=0,total=0;
    warm_outside157(&frame,&next,&total);
    assert(!next && !total);
    space=6u<<20;
    warm_outside157(&frame,&next,&total);
    assert(next==128 && !total);
    resident_bytes=map_budget110()-512*1024;
    warm_outside157(&frame,&next,&total);
    assert(!reads);
    resident_bytes=0;
    reads=23;
    warm_outside157(&frame,&next,&total);
    assert(reads==24 && total==1);
    for(unsigned i=0;i<18;i++){
        reads=0;
        warm_outside157(&frame,&next,&total);
        assert(reads<=4);
    }
    assert(total==48 && warm157==48 && bytes157==48*1024);
    frame.draws.count=1;
    total=0;
    warm_outside157(&frame,&next,&total);
    assert(next==1 && !total);
    printf("PASS: 10000 layouts, %u groups, %u exact duplicates; preload limits OK\n",groups157,skipped157);
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-O2", "-Wall", "-Werror", "-fsanitize=address,undefined",
                    "-x", "c", "-", "-o", "check"], cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
