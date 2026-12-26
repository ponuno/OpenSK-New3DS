#pragma once
#include <math.h>

// CTR OSKP extension v1: normal.w stores ambient loss (0..255). Legacy
// converters zero this byte. Keep the two original lighting curves distinct.
static inline float light95_model(float dot, unsigned char loss) {
    float ambient=.38f-(.38f*.45f*(1.f/255.f))*loss;
    dot=dot>0.f?(dot<1.f?dot:1.f):0.f;
    /* Display multiplier directly: the caller must not divide by 255 and
       multiply back for every vertex. */
    return sqrtf(ambient+.52f*dot);
}

static inline float light95_land(float dot, unsigned char loss) {
    float ambient=.648074f-(.648074f*.20f*(1.f/255.f))*loss;
    return ambient+.351926f*(dot>0.f?dot:0.f);
}
