/* gcc -O2 -fsanitize=address,undefined -no-pie engine/app/ctr/check_clip109.c -o build/check_clip109 */
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t u8;
typedef uint16_t u16;
enum { LAND_NV=289, LAND_NI=1536 };
typedef struct { float xyz[3]; u8 rgba[4]; } WorldVertex96;
typedef struct { WorldVertex96 v[LAND_NV]; float uv[LAND_NV][2]; } LandBatch;
static float planes[5][4]={{0,0,1,2},{1,0,1,2},{-1,0,1,2},{0,1,1,2},{0,-1,1,2}};
#include "clip109.h"

int main(void) {
    static LandBatch src;
    static Tile109 out;
    static u16 idx[LAND_NI];
    tiles109=&out;
    unsigned cuts=0,removed=0;
    for (unsigned i=0;i<LAND_NI;i+=3) {
        idx[i]=0; idx[i+1]=1; idx[i+2]=2;
    }
    for (int i=0;i<4;i++) {
        src.v[i].xyz[2]=16;
        src.v[i].rgba[3]=255;
    }
    assert(!clip_tile109(&out,&src,idx,&cuts,&removed)); /* unchanged */
    src.v[0].xyz[2]=6;
    assert(!clip_tile109(&out,&src,idx,&cuts,&removed)); /* too many new vertices */
    assert(!cuts && !removed);
    for (int i=3;i<LAND_NI;i+=3) idx[i]=3;
    src.v[1].xyz[0]=4;
    src.uv[1][0]=1;
    assert(clip_tile109(&out,&src,idx,&cuts,&removed)==LAND_NI+3);
    assert(cuts==1 && out.v[LAND_NV].xyz[2]==11 && out.uv[LAND_NV][0]==.5f);
    assert(out.v[LAND_NV].rgba[3]==255 && out.v[LAND_NV].xyz[0]==2);
    src.v[1].xyz[2]=6;
    idx[4]=3;
    for (int i=6;i<LAND_NI;i+=3) idx[i+1]=3;
    assert(clip_tile109(&out,&src,idx,&cuts,&removed)==LAND_NI);
    assert(cuts==2);
    idx[2]=0;
    assert(clip_tile109(&out,&src,idx,&cuts,&removed)==LAND_NI-3 && removed==1);
    src.v[3].xyz[0]=100;
    idx[5]=3;
    assert(clip_tile109(&out,&src,idx,&cuts,&removed)==LAND_NI-6 && removed==3);
    return 0;
}
