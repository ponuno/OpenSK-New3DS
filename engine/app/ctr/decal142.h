#pragma once
#include <osk/mesh.h>

/* Sort after the wall, even when its texture id is higher. Bit 23 is
   outside the 1-based map id and inside the third radix byte. */
enum { DECAL142=1u<<23 };
static inline unsigned decal142(const OskMaterial *m,int interior) {
    if (!(m->flags&OSK_MAT_ALPHA_TEST) ||
        (m->flags&(OSK_MAT_ALPHA_BLEND|OSK_MAT_EFFECT|OSK_MAT_SKY|OSK_MAT_WATER|OSK_MAT_REFRACTION)))
        return 0;
    /* Authored surface layers include exterior snow, rope wraps, moss
       and road edges. The same diffuse maps also occur on solid meshes. */
    if (m->flags&OSK_MAT_DECAL) return DECAL142;
    /* As in Vita gfx_resource.c, the single-sided impwall02 overlay
       sits on the corridor shell but lacks the NIF decal flag. */
    return interior && m->diffuse_key==0x409a293723ac9293ULL && !(m->flags&OSK_MAT_TWO_SIDED)
           ? DECAL142 : 0;
}
static inline unsigned texture142(unsigned key) { return (key & ~DECAL142)>>9; }
