#pragma once
#include <stdint.h>

/* Transcode one Vita BC4 block directly to PICA's tiled A8 surface. */
static void glyph113(const uint8_t *src,unsigned width,unsigned height,unsigned x,unsigned y,
                     unsigned step,uint8_t *out,unsigned stride) {
    unsigned w=width/4,h=height/4,m=w<h?w:h;
    unsigned off=((w>h?x:y)&~(m-1))*m+spread84(y&(m-1))+2*spread84(x&(m-1));
    const uint8_t *b=src+8*off;
    unsigned a[8]={b[0],b[1]},n=a[0]>a[1]?7:5;
    for (unsigned i=1;i<n;i++) a[i+1]=((n-i)*a[0]+i*a[1])/n;
    if (n==5) { a[6]=0; a[7]=255; }
    uint64_t bits=0;
    for (unsigned i=0;i<6;i++) bits|=(uint64_t)b[i+2]<<(8*i);
    for (unsigned j=0;j<4;j+=step) for (unsigned i=0;i<4;i+=step) {
        unsigned sum=0;
        for (unsigned dy=0;dy<step;dy++) for (unsigned dx=0;dx<step;dx++)
            sum+=a[(bits>>(3*(4*(j+dy)+i+dx)))&7];
        out[tile84((4*x+i)/step,(4*y+j)/step,stride)]=(sum+step*step/2)/(step*step);
    }
}
