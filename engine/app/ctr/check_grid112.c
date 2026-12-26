#include <assert.h>
#include <stdio.h>
#include "grid112.h"

/* Proxy for a small post-transform cache. Neither policy assumes a measured
 * PICA cache size; hardware timings are the actual acceptance criterion. */
static int misses(const uint16_t *idx,int size,int lru) {
    uint16_t cache[32];
    memset(cache,0xff,sizeof cache);
    int total=0;
    for (int i=0;i<1536;i++) {
        int j=0;
        while (j<size && cache[j]!=idx[i]) j++;
        if (j==size) { j--; total++; }
        else if (!lru) continue;
        memmove(cache+1,cache,j*sizeof *cache);
        cache[0]=idx[i];
    }
    return total;
}

int main(void) {
    uint16_t input[1536],output[1536];
    int seen[512]={0};
    for (int i=0;i<256;i++) {
        int x=i%16,y=i/16,a=y*17+x,odd=(x+y)&1;
        uint16_t pair[]={a,a+1,a+(odd?17:18),a+odd,a+18,a+17};
        memcpy(input+i*6,pair,sizeof pair);
    }
    grid112(output,input);
    for (int i=0;i<512;i++) {
        int found=0;
        for (int j=0;j<512;j++) for (int r=0;r<3;r++) {
            int same=1;
            for (int k=0;k<3;k++) same &= output[3*i+k]==input[3*j+(k+r)%3];
            if (same) { assert(!seen[j]++); found++; }
        }
        assert(found==1);
    }
    for (int size=4;size<=32;size*=2) for (int lru=0;lru<2;lru++) {
        int before=misses(input,size,lru),after=misses(output,size,lru);
        printf("%s %d: %d -> %d\n",lru?"LRU":"FIFO",size,before,after);
        if (size>=8) assert(after<before);
    }
    puts("PASS 512 triangles, original winding and diagonals");
}
