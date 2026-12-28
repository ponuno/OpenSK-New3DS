"""Exercise the CTR vertex allocator with fragmented, pinned and stale ranges."""
from pathlib import Path
import subprocess
import tempfile

land = Path(__file__).with_name("land_gpu.h").read_text()
src = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint64_t u64;
enum { CAP=2048, MODEL_PARTS=128, BOX_CAP=256 };
typedef struct { unsigned mesh,pinned,offset,vertices; void *box; } CachedPart;
typedef struct { unsigned v[CAP][4]; unsigned char uv[CAP*8]; } ModelFrame;
static unsigned stride169;
static CachedPart cache[1024];
static unsigned cursor,arena_end,epoch=42,box_cursor,wrap_waits,retained_vertices;
static unsigned gap_reuses,gap_vertices,fences;
static void model_fence149(void){fences++;}
static u64 svcGetSystemTick(void){static u64 now; return ++now;}
static unsigned seed=7642;
static unsigned rnd(unsigned n){seed=seed*1664525u+1013904223u;return (seed>>8)%n;}
""" + land[land.index("// Return the first modified vertex"):land.index("static void invalidate_mesh")] + r"""
int main(void) {
    static ModelFrame b;
    for(unsigned trial=0;trial<10000;trial++) {
        stride169=(trial&2)?4:8;
        memset(cache,0,sizeof cache);
        unsigned off=0,live=0,n=0,begin[MODEL_PARTS+1],end[MODEL_PARTS+1];
        unsigned before[MODEL_PARTS]={0};
        for(unsigned i=0;i<MODEL_PARTS;i++) {
            unsigned len=1+rnd(72);
            off+=rnd(20);
            if(off+len>CAP)break;
            bool keep=rnd(5)!=0;
            unsigned id=(trial+37*i)%MODEL_PARTS;
            cache[id]=(CachedPart){id+1,keep?epoch:epoch-1,off,len,&b};
            before[id]=keep;
            if(keep) {
                begin[n]=off;end[n++]=off+len;
                live+=len;
            }
            for(unsigned k=0;k<len;k++) {
                b.v[off+k][0]=id; b.v[off+k][3]=k;
                b.uv[(off+k)*stride169]=k; b.uv[(off+k+1)*stride169-1]=id;
            }
            off+=len;
        }
        begin[n]=CAP;
        unsigned need=trial%5?1+rnd(CAP-live):CAP-live;
        unsigned optimal=CAP;
        for(unsigned i=0;i<=n;i++) {
            unsigned used=0;
            for(unsigned j=i;j<=n;j++) {
                if(begin[j]-(i?end[i-1]:0)-used>=need && used<optimal)optimal=used;
                if(j<n)used+=end[j]-begin[j];
            }
        }
        assert(optimal<CAP);
        cursor=arena_end=CAP; fences=0; box_cursor=trial%2?BOX_CAP:0;
        unsigned count=arena154.windows,avoided=arena154.avoided;
        unsigned dirty=reserve_vertices(&b,need);
        assert(fences==1 && dirty<=cursor && cursor+need<=arena_end && arena_end<=CAP);
        assert((arena154.windows!=count)==(optimal>0));
        if(optimal)assert(arena154.avoided-avoided==live-optimal);
        bool used[CAP]={0};
        for(unsigned i=0;i<MODEL_PARTS;i++){
            CachedPart *c=&cache[i];
            if(before[i])assert(c->mesh==i+1);
            if(!c->mesh)continue;
            assert(c->offset>=arena_end || c->offset+c->vertices<=cursor);
            for(unsigned k=0;k<c->vertices;k++){
                unsigned x=c->offset+k;
                assert(x<CAP && !used[x]);
                used[x]=true;
                assert(b.v[x][0]==i && b.v[x][3]==k);
                assert(b.uv[x*stride169]==k && b.uv[(x+1)*stride169-1]==i);
            }
        }
        assert(reserve_vertices(&b,need)==cursor && fences==1);
    }
    printf("PASS: 10000 layouts, %u gaps, %u minimum-copy windows, %u moved, %u outside\n",
           gap_reuses,arena154.windows,arena154.moved,arena154.avoided);
}
"""
with tempfile.TemporaryDirectory() as work:
    subprocess.run(["cc", "-O1", "-Wall", "-Werror", "-fsanitize=address,undefined",
                    "-x", "c", "-", "-o", "check"], cwd=work, input=src, text=True, check=True)
    subprocess.run(["./check"], cwd=work, check=True)
