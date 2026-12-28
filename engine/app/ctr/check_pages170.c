/* cc -no-pie -fsanitize=address,undefined -Ishared/include engine/app/ctr/check_pages170.c -lm -o check170 */
#include <osk/mesh.h>
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "light95.h"
enum { GROUP_INDICES=96, OSK_PASS_OPAQUE=0, POOL170=512*1024 };
typedef struct { u32 mesh,submesh,pass; const float *world; } OskDrawItem;
typedef struct { OskDrawItem *item; unsigned mask,slot; OskMeshLodRange range; } ModelChoice;
static _Alignas(128) u8 pool170[POOL170],blob[8<<20];
static void GSPGPU_FlushDataCache(void *p,unsigned n) {
    assert(!((uintptr_t)p%128) && n%128==0 && (u8 *)p+n<=pool170+POOL170);
}
#include "pages170.h"

int main(int argc,char **argv) {
    assert(argc==2 && (uintptr_t)blob<=UINT32_MAX);
    FILE *f=fopen(argv[1],"rb");
    u32 count;
    u64 toc;
    assert(f && !fseek(f,8,SEEK_SET) && fread(&count,4,1,f));
    assert(!fseek(f,16,SEEK_SET) && fread(&toc,8,1,f));
    const float w[]={1,0,0,0,0,1,0,0,0,0,1,0},dir[]={0,0,1};
    OskDrawItem d={(uintptr_t)blob,0,0,w};
    ModelChoice p={.item=&d};
    unsigned lods=0;
    for (unsigned i=0;i<count;i++) {
        u64 pos;
        u32 size;
        assert(!fseek(f,toc+32*i+8,SEEK_SET) && fread(&pos,8,1,f) && fread(&size,4,1,f));
        assert(size<=sizeof blob && !fseek(f,pos,SEEK_SET) && fread(blob,size,1,f));
        OskMeshHeader *h=(void *)blob;
        if (h->magic!=OSK_MESH_MAGIC || (h->flags&~OSK_MESH_F_LODS)) continue;
        unsigned at=(h->material_offset+h->material_count*sizeof(OskMaterial)+15)&~15u;
        if (at>=h->vertex_offset) continue;
        assert(!memcmp(blob+at,"PG1C",4));
        reset170();
        for (d.submesh=0;d.submesh<h->submesh_count;d.submesh++) {
            OskSubmesh *s=(OskSubmesh *)(blob+h->submesh_offset)+d.submesh;
            p.range.index_first=s->index_first;
            p.range.index_count=s->index_count;
            assert(!h->reserved[1]);
            u32 *off=(u32 *)(blob+at+4)+d.submesh;
            if (!*off) { assert(!resident170(&p,dir)); continue; }
            if (used170>POOL170-65536) { reset170(); resets170++; }
            unsigned before=used170;
            used170=POOL170;
            assert(!resident170(&p,dir));
            used170=before;
            u32 old=*off;
            *off=0xfffffff0;
            assert(!resident170(&p,dir));
            *off=old;
            assert(resident170(&p,dir));
            unsigned slot=p.slot,used=used170;
            const float drift[]={.001f,0,1};
            assert(resident170(&p,drift) && slot==p.slot && used==used170);
            used170=POOL170;
            const float changed[]={.004f,0,1};
            assert(!resident170(&p,changed));
            used170=used;
            Vertex170 *v=(void *)(pool170+slot-1024);
            assert(!memcmp(v+s->vertex_count,blob+h->index_offset+2*s->index_first,2*s->index_count));
            const OskMaterial *m=(const OskMaterial *)(blob+h->material_offset)+s->material;
            for (unsigned j=0;j<s->vertex_count;j++) {
                u8 *src=blob+h->vertex_offset+(s->vertex_first+j)*h->vertex_stride;
                assert(!memcmp(src,v[j].xyz,6) && v[j].xyz[3]==1);
                for (int k=0;k<2;k++) {
                    _Float16 half;
                    memcpy(&half,src+12+2*k,2);
                    float val=(isfinite((float)half)?(float)half:0)*m->uv_scale[k]+m->uv_offset[k];
                    if (k) val=1-val;
                    assert(fabsf(val-v[j].uv[k]/2048.f)<=1.f/4096);
                }
                float l=light95_model((s8)src[10]*(1.f/127),src[11]);
                for (int k=0;k<3;k++) assert(v[j].rgba[k]==(u8)(src[16+k]*l+.5f));
                assert(v[j].rgba[3]==((m->flags&OSK_MAT_VERTEX_ALPHA)?src[19]:255));
            }
            draws170++;
            indices170+=s->index_count;
            if (h->flags&OSK_MESH_F_LODS) {
                OskMeshLodTable *table=(void *)(blob+h->reserved[0]);
                assert(table->magic==OSK_MESH_LOD_MAGIC && table->submesh_count==h->submesh_count);
                for (unsigned k=0;k<table->level_count;k++) {
                    p.range=((OskMeshLodRange *)(table+1))[k*h->submesh_count+d.submesh];
                    if (!p.range.index_count) continue;
                    if (used170>POOL170-65536) {reset170(); resets170++;}
                    assert(resident170(&p,dir));
                    const u8 *indices=pool170+p.slot-1024+16*s->vertex_count;
                    assert(!memcmp(indices,blob+h->index_offset+2*p.range.index_first,2*p.range.index_count));
                    lods++;
                }
            }
        }
    }
    assert(draws170 && loads170+hits170==draws170*2+lods);
    printf("PASS %u pages, %u indices, %u LOD spans, %u resets\n",draws170,indices170,lods,resets170);
    fclose(f);
}
