#pragma once
#include <stdint.h>
#include <string.h>

/* Preserve the OSKL diagonal and winding. Visit narrow vertical strips so
 * the previous row can stay in a small post-transform vertex cache. */
static void grid112(uint16_t *dst,const uint16_t *src) {
    for (unsigned left=0;left<16;left+=4)
        for (unsigned y=0;y<16;y++)
            for (unsigned x=left;x<left+4;x++,dst+=6) {
                /* Alternate direction. A half-turn preserves both winding
                 * and checkerboard parity on this even-sized grid. */
                if (left&4) {
                    const uint16_t *pair=src+6*(16*y+12-left+x-left);
                    for (int k=0;k<6;k++) dst[k]=288-pair[k];
                } else memcpy(dst,src+6*(16*y+x),6*sizeof *src);
            }
}
typedef struct { int16_t xyz[4]; uint8_t rgba[4]; } Short112;
_Static_assert(sizeof(Short112)==12,"short LAND stride");
