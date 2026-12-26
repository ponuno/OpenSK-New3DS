#pragma once
#include <stdint.h>

// 6x6 models, each with a 5x5 hemi-octahedral grid of 32 px views.
enum {
    HZ_MAGIC=0x37325a48, HZ_ATLAS=1024, HZ_TILE=32, HZ_VIEWS=5, HZ_LARGE=9,
    HZ_COLUMNS=6, HZ_MODELS=36, HZ_GRID=1024,
    HZ_X0=-224, HZ_Y0=-164, HZ_WIDTH=469, HZ_HEIGHT=369
};
typedef struct {
    float x,y,z,radius,co,si;
    uint32_t model,tree;
} HzRef;
typedef struct { int16_t z; uint8_t rgb[3],valid; } HzPoint;

// HZ94: row-major camera regions, each with a halo of visible references.
enum {
    HZ94_MAGIC=0x34395a48, HZ94_SIDE=32768, HZ94_RANGE=21000, HZ94_PAD=2048,
    HZ94_X=-8, HZ94_Y=-6, HZ94_COLS=17, HZ94_ROWS=14,
    HZ94_PAGES=HZ94_COLS*HZ94_ROWS, HZ94_MAX_MODELS=512, HZ94_MAX_REFS=16384
};
typedef struct { uint16_t x,y; uint8_t left,top,w,h; } HzCrop;
typedef struct { uint32_t offset,models,refs,tile,rows; } HzPage;
typedef struct { uint32_t magic,models,refs; HzPage pages[HZ94_PAGES]; } HzDirectory;
