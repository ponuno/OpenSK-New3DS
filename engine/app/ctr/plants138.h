#pragma once
#include <osk/mesh.h>

/* CTR-only synthetic grass. Four 20-byte slots per instance in the CPU
   chunk, four 16-byte slots in the existing fenced PICA vertex arena. */
enum { PLANT138=0x8000, TYPES138=64 };
typedef struct { float m[12]; s8 up[3]; u8 shade; } Plant138;
typedef struct {
    unsigned peak,builds,us,expanded,stored,points,draws,submitted,passes,peakSprites,peakPoints;
    unsigned byType[TYPES138],compact[TYPES138];
} Stats138;
extern Stats138 stats138;
extern unsigned mode138;
extern const OskMeshHeader *templates138[TYPES138];
static inline int compatible138(const OskMeshHeader *h) {
    if (h->submesh_count!=1 || h->material_count!=1 ||
        (h->vertex_count!=12 && h->vertex_count!=16) || h->index_count!=h->vertex_count*3/2 ||
        !((h->vertex_format==OSK_VF_STATIC && h->vertex_stride==20) ||
          (h->vertex_format==OSK_VF_STATIC_NM && h->vertex_stride==24))) return 0;
    const u8 *base=(const u8 *)h;
    const OskSubmesh *s=(const void *)(base+h->submesh_offset);
    if (s->material || s->index_first || s->vertex_first ||
        s->vertex_count!=h->vertex_count || s->index_count!=h->index_count) return 0;
    const u16 *idx=(const void *)(base+h->index_offset);
    static const u8 quad[]={0,1,2,2,3,0};
    for (unsigned i=0;i<h->index_count;i++) if (idx[i]!=4*(i/6)+quad[i%6]) return 0;
    return 1;
}
