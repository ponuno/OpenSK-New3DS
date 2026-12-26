#pragma once
#include "../../gfx/ctr/horizon.h"
enum { MAP93_STEP=3, MAP93_W=(HZ_WIDTH-1)/MAP93_STEP+1,
       MAP93_H=(HZ_HEIGHT-1)/MAP93_STEP+1, MAP93_N=MAP93_W*MAP93_H };
typedef struct {
    RwVertex v[MAP93_N];
    float uv[MAP93_N][2];
    u16 idx[6*(MAP93_W-1)*(MAP93_H-1)];
} MapMesh93;
