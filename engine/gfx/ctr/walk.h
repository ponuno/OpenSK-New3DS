#pragma once
#include "river.h"
#include <math.h>
#include <stdbool.h>

typedef int16_t RwFloor[RW_H][RW_W];

static inline int rw_floor(const RwFloor map, float x, float y) {
    int i=(int)floorf((x-rw_origin_x)/RW_STEP), j=(int)floorf((y-rw_origin_y)/RW_STEP);
    if (i<0 || j<0 || i>=RW_W || j>=RW_H) return RW_BLOCKED;
    return map[j][i];
}

static inline bool rw_clear(const RwFloor map, float x, float y, int z) {
    const int dx[]={0,12,-12,0,0}, dy[]={0,0,0,12,-12};
    for (int i=0;i<5;++i) {
        int next=rw_floor(map,x+dx[i],y+dy[i]);
        if (next==RW_BLOCKED || next-z>32 || z-next>64) return false;
    }
    return true;
}

// Axis separation slides along walls. Short substeps prevent tunnelling
// through a one-sample obstacle on a long SD read.
static inline void rw_move(const RwFloor map, float *x, float *y, float dx, float dy) {
    int steps=1+(int)(fmaxf(fabsf(dx),fabsf(dy))/6);
    for (int i=0;i<steps;++i) {
        int z=rw_floor(map,*x,*y);
        float sx=dx/steps, sy=dy/steps;
        if (rw_clear(map,*x+sx,*y,z)) *x+=sx;
        else if (fabsf(sx)>fabsf(sy)) {
            // Round a grid corner only if the centre is open and both
            // the lateral displacement and destination clear the capsule.
            for (int side=-1;side<=1;side+=2) {
                float ny=*y+side*12;
                if (rw_floor(map,*x+sx,*y)!=RW_BLOCKED && rw_clear(map,*x,ny,z) &&
                    rw_clear(map,*x+sx,ny,z)) { *x+=sx; *y=ny; break; }
            }
        }
        if (rw_clear(map,*x,*y+sy,z)) *y+=sy;
        else if (fabsf(sy)>fabsf(sx)) {
            for (int side=-1;side<=1;side+=2) {
                float nx=*x+side*12;
                if (rw_floor(map,*x,*y+sy)!=RW_BLOCKED && rw_clear(map,nx,*y,z) &&
                    rw_clear(map,nx,*y+sy,z)) { *y+=sy; *x=nx; break; }
            }
        }
    }
}
