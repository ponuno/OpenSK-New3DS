#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

typedef struct {
    u32 cell,offset;
    int origin[3];
    u16 dims[3],step;
    u32 hash;
} Probe168;
_Static_assert(sizeof(Probe168)==32,"PRB1 row");
static Probe168 grid168;
static u8 *rgb168;
static u32 cell168;
static unsigned skins168,lit168;

static u32 hash168(u32 h,const u8 *p,unsigned n) {
    while(n--) h=(h^*p++)*16777619u;
    return h;
}

static u8 *read168(FILE *f,u32 cell) {
    u32 header[2];
    if (fread(header,8,1,f)!=1 || header[0]!=0x31425250 || header[1]>4096) return NULL;
    unsigned lo=0,hi=header[1];
    while (lo<hi) {
        unsigned i=(lo+hi)/2;
        Probe168 g;
        if (fseek(f,8+i*32,SEEK_SET) || fread(&g,sizeof g,1,f)!=1) return NULL;
        if (g.cell<cell) { lo=i+1; continue; }
        if (g.cell>cell) { hi=i; continue; }
        u64 n=(u64)g.dims[0]*g.dims[1]*g.dims[2];
        if (g.dims[0]<2 || g.dims[1]<2 || g.dims[2]<2 || n>65536 ||
            g.step<96 || g.step>512 || g.offset<8+32*header[1] || g.offset>0x7ff00000 ||
            fseek(f,g.offset,SEEK_SET)) return NULL;
        unsigned bytes=(unsigned)n*3;
        u8 *p=malloc(bytes);
        if (!p) return NULL;
        if (fread(p,1,bytes,f)!=bytes || hash168(hash168(2166136261u,(const u8 *)&g,28),p,bytes)!=g.hash) {
            free(p);
            return NULL;
        }
        grid168=g;
        return p;
    }
    return NULL;
}

/* Published by the main thread before dispatch. No mutable interpolation cache. */
static u32 sample168(float x,float y,float z) {
    const Probe168 *g=&grid168;
    float p[3]={x,y,z},frac[3];
    unsigned at=0,stride=3;
    for (int k=0;k<3;k++) {
        float u=(p[k]-g->origin[k])/g->step;
        if (!(u>=0 && u<g->dims[k]-1)) return 0;
        unsigned j=(unsigned)u;
        frac[k]=u-j;
        at+=stride*j;
        stride*=g->dims[k];
    }
    unsigned dy=g->dims[0]*3,dz=dy*g->dims[1];
    u32 color=0;
    for (int k=0;k<3;k++) {
        const u8 *a=rgb168+at+k;
        float sum=0;
        for (int j=0;j<4;j++) {
            const u8 *v=a+(j&1?dy:0)+(j&2?dz:0);
            sum+=(v[0]+frac[0]*(v[3]-v[0]))*(j&1?frac[1]:1-frac[1])*(j&2?frac[2]:1-frac[2]);
        }
        color|=(u32)(sum+.5f)<<(8*k);
    }
    return color;
}
static inline void apply168(u8 *rgba,u32 color) {
    for (int k=0;k<3;k++,color>>=8) {
        unsigned value=rgba[k]+((rgba[k]*(color&255)+128)>>8);
        rgba[k]=value>255?255:value;
    }
}
