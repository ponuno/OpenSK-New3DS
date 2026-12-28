/* Expand the indexed dome and compare every corner with the old triangle list. */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef uint16_t u16;
typedef struct {float xyz[3],rgba[4];} RwVertex;
enum { SKY_N=165 };
static struct {
    RwVertex sky[SKY_N];
    float sky_uv[SKY_N*2];
    u16 dome[768];
} data,*fx=&data;
#include "dome162.h"
int main(void) {
    dome162();
    static const float z[]={-1.57f,-.04f,.18f,.72f,1.5707963f};
    unsigned n=0;
    for (int r=0;r<4;r++) for (int i=0;i<32;i++) for (int k=0;k<6;k++) {
        static const int corner[]={0,1,2,2,1,3};
        float u=(i+corner[k]%2)/32.f,a=u*2*M_PI,h=z[r+corner[k]/2];
        RwVertex v={{4000*cosf(a)*cosf(h),4000*sinf(a)*cosf(h),4000*sinf(h)},{1,1,1,1}};
        unsigned j=fx->dome[n++];
        assert(j<SKY_N && j/33==(unsigned)(r+corner[k]/2));
        assert(!memcmp(&v,fx->sky+j,sizeof v));
        assert(fx->sky_uv[2*j]==u && fx->sky_uv[2*j+1]==(float)(.5f+h/M_PI));
        float dz=v.xyz[2]*(1.f/4000.f),den=(dz>0.f?dz:0.f)+.15f;
        for (int t=0;t<2;t++) {
            float d=v.xyz[t]*(1.f/4000.f);
            assert(cloud162[j][t]==d/den*.25f);
        }
    }
    assert(n==768);
    puts("PASS: 768 corners, identical XYZ, ring, seam, UV and cloud projection");
}
