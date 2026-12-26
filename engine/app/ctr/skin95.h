/* CTR-only OSKM extension inserted before the self-contained OSKW tail.
 * Its offset bounds the preceding directory and all LOD data.
 * The original vertices remain authoritative (including chargen morphs). */
#pragma once
#include <osk/mesh.h>
#include <osk/skin.h>

#define SKIN95_FLAG 0x4000u
#define SKIN95_MAGIC OSK_FOURCC('S','9','5','1')

typedef struct {
    u16 source;
    u8 bone[2], weight[2];
} Skin95Ref;

typedef struct {
    u32 offset, vertices, indices, palette;
    /* At offset: u8 palette[] padded to even, Skin95Ref[], u16 indices[]. */
} Skin95Range;

typedef struct {
    u32 magic, first;
    u16 mid, far_dist, count, profile;
} Skin95Footer;
OSK_STATIC_ASSERT(sizeof(Skin95Ref)==6 && sizeof(Skin95Range)==16 && sizeof(Skin95Footer)==16,
                  "CTR skin LOD layout");

/* Ranges are interleaved mid/far per submesh immediately before the footer. */
static inline const Skin95Range *skin95_choose(const OskMeshHeader *h, unsigned sub,
        unsigned palette, const float *world, const float *eye, int first_person,
        float posed_distance,unsigned minimum) {
    if (first_person || !(h->flags & SKIN95_FLAG) || !world || sub>=h->submesh_count) return NULL;
    const u8 *base=(const u8 *)h;
    u32 end=h->reserved[0], bytes=2u*h->submesh_count*sizeof(Skin95Range);
    if (end<sizeof(Skin95Footer)+bytes || (end&15)) return NULL;
    const Skin95Footer *f=(const Skin95Footer *)(base+end-sizeof(*f));
    if (f->magic!=SKIN95_MAGIC || f->count!=h->submesh_count || !f->mid || f->mid>=f->far_dist)
        return NULL;
    /* One reference point for clothing and body; compensate uniform scale
       and avoid premature transitions on unusually large creatures. */
    float scale2=world[0]*world[0]+world[1]*world[1]+world[2]*world[2];
    float x=world[3]-eye[0]+85.f*world[2], y=world[7]-eye[1]+85.f*world[6];
    float z=world[11]-eye[2]+85.f*world[10], d2=x*x+y*y+z*z;
    if (posed_distance>=0) d2=posed_distance*posed_distance;
    if (h->sphere[3]>120.f) scale2*=h->sphere[3]*h->sphere[3]/14400.f;
    if (!(scale2>0.f && (minimum || d2>=scale2*f->mid*f->mid))) return NULL;
    u32 limit=end-sizeof(*f)-bytes;
    const Skin95Range *r=(const Skin95Range *)(base+limit)+2*sub+(minimum>=2 || d2>=scale2*f->far_dist*f->far_dist);
    const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+sub;
    if (!r->vertices || r->vertices>s->vertex_count || !r->indices || r->indices>s->index_count ||
        !r->palette || r->palette>palette || (r->offset&1) || r->offset<f->first ||
        (u64)r->offset+((r->palette+1)&~1u)+6ull*r->vertices+2ull*r->indices>limit) return NULL;
    return r;
}
static inline const Skin95Range *skin95_select(const OskMeshHeader *h,unsigned sub,
        unsigned palette,const float *world,const float *eye,int first_person) {
    return skin95_choose(h,sub,palette,world,eye,first_person,-1.f,0);
}

static inline const Skin95Ref *skin95_refs(const u8 *base,const Skin95Range *r) {
    return (const Skin95Ref *)(base+r->offset+((r->palette+1)&~1u));
}
