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

#ifdef OSK_CTR
static unsigned light_hits135,light_checks135;
/* Cache the exact scalar result, including the baked ambient loss. */
static inline float light_model135(float dot,unsigned char loss) {
    static struct {float dot,value; unsigned char loss,valid;} table[256];
    u32 bits;
    memcpy(&bits,&dot,sizeof bits);
    unsigned i=((bits^(bits>>16))*2654435761u>>24)^loss;
    light_checks135++;
    if (table[i].valid && table[i].dot==dot && table[i].loss==loss) {
        light_hits135++;
        return table[i].value;
    }
    table[i].valid=1;
    table[i].loss=loss;
    table[i].dot=dot;
    return table[i].value=light95_model(dot,loss);
}
#endif

static inline float light95_land(float dot, unsigned char loss) {
    float ambient=.648074f-(.648074f*.20f*(1.f/255.f))*loss;
    return ambient+.351926f*(dot>0.f?dot:0.f);
}
