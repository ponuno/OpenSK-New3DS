"""Run from repo root with Linux gcc. No SDK, game data or shared build."""
from pathlib import Path
import subprocess
import tempfile


def section(path, left, right):
    text = Path("engine", path).read_text(encoding="utf-8")
    i = text.index(left)
    return text[i:text.index(right, i)]


def dyn(left, right):
    return section("app/ctr/dynamic92.h", left, right)


def actor(left, right):
    return section("actor/actor.c", left, right)


def ai(left, right):
    return section("quest/quest_ai.c", left, right)


source = r"""
#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "quest/quest_internal.h"
#include "anim/anim.h"
#include "app/app.h"
#include "app/ctr/skin95.h"
#define MAX_ACTORS 64
static struct { u32 actor_refs[64], ref_slots[128][2]; } G;
typedef struct {
    u32 entries, submesh_count;
    u16 *repeat, *entry_skel;
    OskAnimMat34 *entry_inv;
} SkinSlot;
#define osk_heap_alloc(heap,bytes,alignment) malloc(bytes)
#define OSK_CTR 1
static bool npc111 = true;
typedef struct { float dist,detail_dist; } Actor;
static u32 depth(Actor *a,u32 i,u32 d) {
""" + actor("#ifdef OSK_CTR\n        if (npc111)", "        f32 sv = a->sun_vis") + """
    return d;
}
""" + actor("static void actor_ref_set", "\n}\n\n") + "\n}\n" + \
    actor("static int actor_slot(", "\n}\n") + "\n}\n" + \
    actor("static void skin_repeats(", "static void skin_parse(") + \
    ai("static void ai_hash_rebuild(", "static AiActor *ai_find(") + \
    ai("#define SCAN_SEEN_CAP", "/* Returns 1 if actor is valid") + \
    dyn("enum {\n    DYN_SKIN_CHOICES", "typedef struct {") + \
    dyn("typedef struct {\n    const OskDrawItem *d;", "static void dyn_ptc_indices") + \
    dyn("static bool dyn_player(", "static unsigned dyn_map(") + \
    dyn("static bool skin_room111(", "static void dyn_prepare(") + \
    "\n#undef OSK_LOGI\n#define OSK_LOGI(...) ((void)0)\n" + \
    dyn("static const Skin95Range *skin_plan96", "/* CPU-only staging.") + r"""
static OskQuestSys qs;
static _Alignas(16) u8 mesh[65536];
static OskDrawItem items[DYN_SKIN_CHOICES];
static float world[12]={1,0,0,0,0,1,0,0,0,0,1};
static void crowd(unsigned count,unsigned per,float distance) {
    assert((uintptr_t)mesh<=UINT32_MAX); /* linked -no-pie */
    OskMeshHeader *h=(void*)mesh;
    h->flags=SKIN95_FLAG;
    h->submesh_count=1;
    h->submesh_offset=512;
    h->reserved[0]=60000;
    OskSubmesh *s=(void*)(mesh+512);
    s->vertex_count=4000; s->index_count=12000;
    OskSkinHeader *sh=(void*)(mesh+60000);
    sh->palette_offset=61000;
    ((OskSkinSubmesh*)(mesh+61000))->palette_count=2;
    Skin95Footer *foot=(void*)(mesh+60000-sizeof *foot);
    *foot=(Skin95Footer){SKIN95_MAGIC,1024,215,760,1,0};
    Skin95Range *r=(Skin95Range*)foot-2;
    r[0]=(Skin95Range){1024,2000,6000,2};
    r[1]=(Skin95Range){30000,500,1500,2};
    OskAppFrame f={0};
    f.view.z_far=16777215.f;
    f.draws.items=items;
    dyn_skin_count=count*per;
    for (unsigned j=0;j<dyn_skin_count;j++) {
        unsigned i=j%count;
        items[j]=(OskDrawItem){.mesh=(u32)(uintptr_t)mesh,.world=world,.snow=OSK_DRAW_BODY,
            .pass=j<count?OSK_PASS_OPAQUE:OSK_PASS_TRANSLUCENT,.sort_key=100+i};
        float dist=i?distance+i:100;
        dyn_skin[j]=(DynChoice){.d=items+j,.score=16777216.f-dist,.x=dist};
    }
    dyn_sort(dyn_skin,dyn_skin_count);
    skin_plan_frame96(&f);
    unsigned nv=0;
    for (unsigned j=0;j<dyn_skin_count;j++) {
        assert(dyn_skin[j].d->sort_key==100+j/per);
        assert(skin_plan96[j]==skin_plan96[j-j%per]);
        nv+=skin_plan96[j]?skin_plan96[j]->vertices:4000;
    }
    assert(nv<=DYN_SKIN_NV && nv*3<=DYN_SKIN_NI);
    printf("crowd %u x %u: groups=%u vertices=%u omitted=%u\n", count,per,skin_groups96,nv,skin_omitted96);
}
int main(void) {
    for (unsigned i=0;i<64;i++) {
        Actor a={.dist=215};
        for (u32 j=0;j<4;j++) {
            u32 d=depth(&a,i,j*0x555555);
            assert(d>1 && d<0xfffffe && !(d&1) && ((d>>1)&63)==i);
        }
        a.dist=209; depth(&a,i,200); assert(a.detail_dist==215);
        a.dist=199; depth(&a,i,200); assert(a.detail_dist==199);
    }
    unsigned linear=0,candidates=0;
    srand(111);
    for (int k=0;k<100000;k++) {
        actor_ref_set(rand()%64,rand()%5?rand()%255+1:0);
        u32 ref=rand()%256;
        int want=-1;
        for (int i=0;ref && i<64;i++) {
            linear++;
            if (G.actor_refs[i]==ref) { want=i; break; }
        }
        if (ref) for (int w=0;w<2;w++)
            candidates+=__builtin_popcount(G.ref_slots[(ref*2654435761u)>>25][w]);
        assert(actor_slot(ref)==want);
    }
    printf("actor ref comparisons: %u linear, <=%u indexed\n",linear,candidates);
    for (int i=0;i<96;i++) qs.ai_ref[i]=i*1024+1;
    ai_hash_rebuild(&qs);
    for (int i=0;i<96;i++) {
        assert(ai_slot_of(&qs,i*1024+1)==i);
        assert(ai_slot_of(&qs,i*1024+2)==-1);
        assert(scan_want_add(i*1024+1));
    }
    for (int i=0;i<96;i++) assert(scan_wanted(i*1024+1));
    memset(&s_scan,0,sizeof s_scan);
    for (int i=1;i<=1024;i++) scan_seen_set(i,SCAN_ST_OK);
    assert(scan_want_add(4096) && scan_wanted(4096) && !scan_wanted(4097));
    OskAnimMat34 model[32],inv[96],out[96],expected[96];
    u16 bone[96];
    for (int i=0;i<96;i++) {
        bone[i]=i%32;
        for (int j=0;j<12;j++) {
            model[i%32][j]=rand()*.001f;
            inv[i][j]=(i%32+j)*.31f;
        }
    }
    SkinSlot s={96,3,NULL,bone,inv};
    skin_repeats(&s,bone);
    skin_palette(&s,model,out);
    osk_anim_skin_matrices(model,bone,inv,96,expected);
    assert(!memcmp(out,expected,sizeof out));
    for (int i=0;i<96;i++) assert(s.repeat[i]==i%32);
    free(s.repeat);
    /* Different mesh bones may map to the same skeleton index. A collision
       in the small first-occurrence table must preserve both inverse binds. */
    u16 mesh_bone[96];
    for (int i=0;i<96;i++) {
        mesh_bone[i]=i%32+(i>=32?256:0);
        if (i>=32) inv[i][0]+=2.f;
    }
    skin_repeats(&s,mesh_bone);
    skin_palette(&s,model,out);
    osk_anim_skin_matrices(model,bone,inv,96,expected);
    assert(!memcmp(out,expected,sizeof out));
    free(s.repeat);
    float cut=-1;
    for (int pass=0;pass<8;pass++) for (int i=0;i<64;i++)
        if (skin_room111(i,&cut)) dyn_skin[dyn_skin_count++].score=i;
    assert(dyn_skin_count==384);
    for (int i=0;i<64;i++) {
        int n=0;
        for (unsigned j=0;j<dyn_skin_count;j++) n+=dyn_skin[j].score==i;
        assert(n==(i>=16?8:0));
    }
    crowd(24,3,650);
    assert(skin_groups96==24 && skin_plan96[0]->vertices==2000);
    crowd(64,3,650);
    assert(skin_groups96==37 && skin_omitted96==27);
    crowd(6,2,650);
    assert(!skin_plan96[0] && skin_plan96[2]->vertices==2000);
    crowd(14,3,740);
    assert(skin_groups96==14 && skin_plan96[3]->vertices==500);
    npc111=false;
    crowd(14,3,740);
    assert(skin_groups96==14 && skin_plan96[3]->vertices==2000);
    crowd(24,3,650);
    assert(skin_plan96[0]->vertices==500);
}
"""

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp, "check_npc111")
    subprocess.run(["gcc", "-O2", "-Iengine", "-Ishared/include", "-no-pie",
                    "-fsanitize=address,undefined", "-ffunction-sections", "-Wl,--gc-sections",
                    "-x", "c", "-", "engine/anim/anim.c", "-lm", "-o", exe],
                   input=source, text=True, check=True)
    subprocess.run([exe], check=True)
