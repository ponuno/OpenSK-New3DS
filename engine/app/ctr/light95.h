#pragma once
#include <math.h>

// CTR OSKP extension v1: normal.w stores ambient loss (0..255). Legacy
// converters zero this byte. Keep the two original lighting curves distinct.
static inline float light95_model(float dot, unsigned char loss) {
    float ambient=.38f-(.38f*.45f/255.f)*loss;
    return sqrtf(ambient+.52f*fminf(1,fmaxf(0,dot)))/255;
}

static inline float light95_land(float dot, unsigned char loss) {
    float ambient=.648074f-(.648074f*.20f/255.f)*loss;
    return (ambient+.351926f*fmaxf(0,dot))/255;
}
