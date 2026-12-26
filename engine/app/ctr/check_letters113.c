#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned spread84(unsigned n) {
    unsigned s=0;
    for (unsigned i=0;i<10;i++) s|=((n>>i)&1)<<(2*i);
    return s;
}
static unsigned tile84(unsigned x,unsigned y,unsigned w) {
    return (y/8)*8*w+(x/8)*64+spread84(x%8)+2*spread84(y%8);
}
#include "letters113.h"

int main(void) {
    static uint8_t src[2048*16/2],dst[2048*16];
    for (unsigned block=0;block<sizeof src/8;block++) {
        uint8_t *b=src+block*8;
        b[0]=block%2?0:255; b[1]=255-b[0];
        for (int i=0;i<16;i++) {
            unsigned code=(i+block)&7,shift=i*3;
            b[2+shift/8]|=code<<(shift%8);
            if (shift%8>5) b[3+shift/8]|=code>>(8-shift%8);
        }
    }
    const unsigned lut[2][8]={{255,0,218,182,145,109,72,36},{0,255,51,102,153,204,0,255}};
    for (unsigned step=1;step<=4;step*=2) {
        unsigned stride=2048/step;
        memset(dst,0,sizeof dst);
        for (unsigned y=0;y<4;y++) for (unsigned x=0;x<512;x++)
            glyph113(src,2048,16,x,y,step,dst,stride);
        for (unsigned y=0;y<16;y+=step) for (unsigned x=0;x<2048;x+=step) {
            unsigned block=(x/16)*16+spread84(y/4)+2*spread84(x/4%4),sum=0;
            for (unsigned j=y;j<y+step;j++) for (unsigned i=x;i<x+step;i++)
                sum+=lut[block%2][(block+j%4*4+i%4)%8];
            assert(dst[tile84(x/step,y/step,stride)]==(sum+step*step/2)/(step*step));
        }
    }
    puts("PASS BC4 coverage, both palettes, 2048x16, 1x/2x/4x");
}
