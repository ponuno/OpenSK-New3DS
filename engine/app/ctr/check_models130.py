"""Host regression checks for the CTR-only model paths, without a PICA context."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parent
land = (root / "land_gpu.h").read_text()
clusters = (root / "clusters.h").read_text()


def section(start, end):
    a = land.index(start)
    return land[a:land.index(end, a)]


src = r"""
#include <osk/mesh.h>
#include <math.h>
#include <string.h>
#include <assert.h>
#include <stdbool.h>
typedef struct { unsigned mesh,submesh; const float *world; } OskDrawItem;
static unsigned held129,pinned128,epoch=12;
static bool detail_only,rgb168;
""" + clusters[clusters.index("static OskMeshLodRange detail_range"):] + r"""
static const float identity111[12]={1,0,0,0,0,1,0,0,0,0,1,0};
typedef struct {unsigned pinned,mesh,sub; float world[12],sun[3];} CachedPart;
static CachedPart cache[1024];
typedef struct {unsigned slot,previous; const OskDrawItem *item;} ModelChoice;
static struct {struct {unsigned slot;} item[1];} saved;
typedef struct {float x,y,z,w;} Vec;
#define FVec4_New(a,b,c,d) ((Vec){a,b,c,d})
""" + section("static unsigned claim_part(", "// Return the first modified vertex") + r"""
static bool lighting(bool compact130,bool was_local,bool local) {
    struct {bool local; float light_sun[3];} part={.local=local},*c=&part;
    float sun[3]={0};
    bool moved=true;
""" + section("        bool light_same=moved", "        nv=moved?") + r"""
    return light_same;
}
int main(void) {
    assert(!lighting(true,false,true));
    assert(lighting(true,true,true) && lighting(true,false,false) && lighting(false,false,true));
    OskDrawItem d={16,0,identity111};
    bool moved;
    float sun[3]={0,0,1};
    unsigned id=claim_part(&d,identity111,sun,&moved);
    cache[id].mesh=d.mesh;
    memcpy(cache[id].world,identity111,sizeof identity111);
    saved.item[0].slot=id;
    ModelChoice x={0,0,&d},y={0,1,&d},z=y,*choices[]={&x,&y,&z};
    unsigned selected=3;
    bool pin128=true,moved96[3]={0};
    struct Frame {struct {float sun_dir[3];} view;} frame={0},*f=&frame;
    epoch++;
""" + section("    if (pin128) for", "    for (unsigned i=0;i<selected;i++) {\n        if (native170") + r"""
    assert(y.slot==id && x.slot==1024 && z.slot==1024 && pinned128==1 && !moved96[1]);
    // A previous page offset must never address the normal 1024-slot cache.
    saved.item[0].slot=1024+524160;
""" + section("    if (pin128) for", "    for (unsigned i=0;i<selected;i++) {\n        if (native170") + r"""
    assert(y.slot==1024 && z.slot==1024 && pinned128==1);
    float other[12]={0};
    assert(claim_part(&d,other,sun,&moved)!=id);
    struct {OskMeshHeader h; OskMeshLodTable t; OskMeshLodRange range;} m={0};
    m.h.flags=OSK_MESH_F_LODS; m.h.submesh_count=1; m.h.reserved[0]=sizeof m.h;
    m.t.magic=OSK_MESH_LOD_MAGIC; m.t.submesh_count=m.t.level_count=1;
    m.t.error[0]=4.2f; m.range.index_count=30;
    OskSubmesh sub={.index_count=90};
    #define COUNT(dist,prev) detail_range(&m.h,&sub,&d,(dist)*(dist),1,100,true,prev).index_count
    assert(COUNT(290,0)==30 && COUNT(290,90)==90 && COUNT(290,30)==30);
    assert(COUNT(279,30)==90 && COUNT(320,90)==30 && held129==1);
    struct {Vec r[3];} model;
    const float w0[12]={0,-2,0,8192,1,0,0,-7683,0,0,.75f,77},*w=w0;
    const float s[]={.021f,.005f,.016f},p[]={42,-1,71};
""" + section("                for (int r=0;r<3;r++,w+=4)\n                    model.r", "                if (!g->native) draws130++;") + r"""
    for (int n=-32768;n<=32767;n+=257) for (int r=0;r<3;r++) {
        Vec v=model.r[r];
        const float *row=w0+4*r;
        float target=row[3];
        for (int k=0;k<3;k++) target+=row[k]*(n*s[k]+p[k]);
        assert(fabsf(target-(v.x*n+v.y*n+v.z*n+v.w))<.002f);
    }
}
"""
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "check"
    subprocess.run(["gcc", "-O1", "-fsanitize=address,undefined", "-I", root.parents[2] / "shared/include",
                    "-x", "c", "-", "-lm", "-o", exe], input=src, text=True, check=True)
    subprocess.run([exe], check=True)
print("PASS: reserved instances, duplicate claims, LOD hysteresis, signed position transform")
