#pragma once
#include "gfx/ctr/horizon.h"

/* A LAND quadrant spans two horizon intervals. Every LAND LOD retains
   the same 17 samples on each side. S,E,N,W run in increasing x or y. */
enum { EDGE131=17, MAX131=64 };
static unsigned sample131(unsigned side,unsigned i) {
    static const unsigned first[]={0,16,272,0};
    return first[side]+i*((side&1)?17:1);
}
static bool ridge131(const HzPoint *points,int qx,int qy,unsigned side,float z[3]) {
    int x=qx*2+(side==1?2:0)-HZ_X0,y=qy*2+(side==2?2:0)-HZ_Y0;
    for (unsigned i=0;i<3;i++) {
        if ((unsigned)x>=HZ_WIDTH || (unsigned)y>=HZ_HEIGHT) return false;
        const HzPoint *p=points+y*HZ_WIDTH+x;
        if (!p->valid) return false;
        z[i]=2.f*p->z-100.f; /* horizon_update */
        if (side&1) y++; else x++;
    }
    return true;
}
static float height131(const float z[3],unsigned i) {
    unsigned j=i>=8;
    return z[j]+(z[j+1]-z[j])*((i-j*8)*.125f);
}
typedef struct { int x,y; unsigned mesh,quad; } Patch131;
static unsigned exposed131(const Patch131 *list,unsigned n,unsigned i) {
    unsigned mask=15;
    for (unsigned j=0;j<n && mask;j++) {
        int dx=list[j].x-list[i].x,dy=list[j].y-list[i].y;
        if (!dx && dy==-1) mask&=~1u;
        if (dx==1 && !dy) mask&=~2u;
        if (!dx && dy==1) mask&=~4u;
        if (dx==-1 && !dy) mask&=~8u;
    }
    return mask;
}
