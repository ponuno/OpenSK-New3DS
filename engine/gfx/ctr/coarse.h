#pragma once
#include <3ds.h>
#include <string.h>

// Coarse LAND retains every boundary vertex so adjacent levels meet exactly.
static u16 *coarse;
static int coarse_count;
static void build_coarse(void) {
    for (int y=0;y<16;y+=2) for (int x=0;x<16;x+=2) {
        int a=y*17+x;
        if (x && y && x<14 && y<14) {
            u16 square[]={a,a+2,a+36,a,a+36,a+34};
            memcpy(coarse+coarse_count,square,sizeof(square));
            coarse_count+=6;
            continue;
        }
        u16 ring[8];
        int n=0;
        ring[n++]=a;
        if (!y) ring[n++]=a+1;
        ring[n++]=a+2;
        if (x==14) ring[n++]=a+19;
        ring[n++]=a+36;
        if (y==14) ring[n++]=a+35;
        ring[n++]=a+34;
        if (!x) ring[n++]=a+17;
        for (int i=0;i<n;++i) {
            coarse[coarse_count++]=a+18;
            coarse[coarse_count++]=ring[i];
            coarse[coarse_count++]=ring[(i+1)%n];
        }
    }
    GSPGPU_FlushDataCache(coarse,coarse_count*sizeof(*coarse));
}
