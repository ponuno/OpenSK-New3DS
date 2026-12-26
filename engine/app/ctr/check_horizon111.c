/* Host-side regression test for the exact order and padded candidate bounds. */
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "../../gfx/ctr/horizon.h"
enum { HZ_BINS_X=60,HZ_BINS_Y=47 };
static HzRef hz_refs[5000];
static int hz_heads[HZ_BINS_Y][HZ_BINS_X],hz_next[5000],hz_page;
static unsigned hz_tile;
#include "../../gfx/ctr/horizon111.inc"

static bool accepted(int k,float x,float y) {
    const HzRef *p=hz_refs+k;
    float r=hz_tile?p->radius:p->radius*(p->model<HZ_LARGE?62.f/64:30.f/32);
    float dx=x-p->x,dy=y-p->y,d=dx*dx+dy*dy;
    if (r<160 || d>21000.f*21000.f || d<2800.f*2800.f || d<16*r*r) return false;
    return !hz_tile || !((r<300 && d>11000.f*11000.f) || (r<480 && d>16000.f*16000.f));
}
int main(void) {
    memset(hz_heads,-1,sizeof hz_heads);
    for (int k=0;k<4000;k++) {
        int i=k%7,j=k/7%7;
        hz_next[k]=hz_heads[j][i]; hz_heads[j][i]=k;
        hz_refs[k]=(HzRef){.x=(float)(k*83%45000)-22000,.y=(float)(k*67%40000)-20000,
                           .radius=(float)(k*43%800),.model=(unsigned)k%20};
    }
    for (hz_tile=0;hz_tile<=32;hz_tile+=32) {
        assert(hz_candidates111(0,0,3,3));
        for (int a=0;a<360;a++) {
            float x=255.9f*cosf(.0174533f*a),y=255.9f*sinf(.0174533f*a);
            assert(hz_candidates111(x,y,3,3));
            for (int b=0;b<49;b++) {
                unsigned t=hz111.first[b],end=hz111.first[b+1];
                for (int k=hz_heads[b/7][b%7];k>=0;k=hz_next[k]) {
                    if (!accepted(k,x,y)) continue;
                    while (t<end && !accepted(hz111.refs[t],x,y)) t++;
                    assert(t<end && hz111.refs[t++]==(unsigned)k);
                }
                while (t<end) assert(!accepted(hz111.refs[t++],x,y));
            }
        }
    }
    assert(hz111.hits==720 && hz111.builds==2);
    assert(hz_candidates111(257,0,3,3) && hz111.builds==3);
    memset(hz_heads,-1,sizeof hz_heads);
    for (int k=0;k<5000;k++) {
        hz_refs[k]=(HzRef){.x=5000,.radius=250};
        hz_next[k]=k-1;
    }
    hz_heads[0][0]=4999;
    hz_page++;
    assert(!hz_candidates111(0,0,0,0) && hz111.overflows==1);
    assert(!hz_candidates111(1,1,0,0) && hz111.overflows==1);
    puts("PASS horizon cache: 720 poses, 4000 refs, page and overflow fallback");
}
