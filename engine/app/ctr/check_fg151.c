#include <assert.h>
#include <stdio.h>
#include "warp151.h"

int main(void) {
    float view[]={1,0,0,0, 0,1,0,0, 0,0,1,0}, eye[]={0,0,0};
    Warp151 w;
    float uv[2];
    assert(predict151(&w,view,view,eye,eye,1.f,.5f,2048));
    for (int low=0;low<2;low++) {
        int width=low?320:400,height=low?192:240;
        for (int x=0;x<=16;x++) for (int y=0;y<=10;y++) {
            assert(sample151(&w,y/5.f-1,x/8.f-1,uv,width,height));
            assert(fabsf(uv[0]*256-(.5f+(height-1)*y/10.f))<.001f);
            assert(fabsf(uv[1]*512-(512-width+.5f+(width-1)*x/16.f))<.001f);
        }
    }
    float move[]={16,0,0};
    assert(predict151(&w,view,view,eye,move,1,.5f,2048));
    assert(sample151(&w,0,0,uv,400,240) && uv[1]*512<312);
    float c=cosf(.03f),s=sinf(.03f);
    float turn[]={c,0,s,0, 0,1,0,0, -s,0,c,0};
    assert(predict151(&w,view,turn,eye,eye,1,.5f,2048));
    assert(sample151(&w,0,0,uv,400,240) && uv[1]*512<312);
    assert(sample151(&w,0,-1,uv,400,240) && uv[1]*512>=112.5f);
    /* Compare the linear prediction with an independent half-step rotation.
       Keep the comparison inside the image, away from edge clamping. */
    for (int step=-30;step<=30;step++) {
        float angle=step*.001f,ca=cosf(angle),sa=sinf(angle);
        float pitch[]={1,0,0,0, 0,ca,sa,0, 0,-sa,ca,0};
        assert(predict151(&w,view,pitch,eye,eye,1.f,.5f,1024));
        float ch=cosf(angle*.5f),sh=sinf(angle*.5f);
        for (int i=-8;i<=8;i++) for (int j=-8;j<=8;j++) {
            float x=i*.1f,y=j*.1f;
            assert(sample151(&w,x,y,uv,400,240));
            float z=ch-x*w.ty*sh;
            float u=(x*w.ty*ch+sh)/(z*w.ty),v=y/z;
            assert(fabsf(uv[0]*256-(120+119.5f*u))<.1f);
            assert(fabsf(uv[1]*512-(312+199.5f*v))<.1f);
        }
    }
    move[0]=1000;
    assert(!predict151(&w,view,turn,eye,move,1,.5f,2048));
    turn[0]=0;
    assert(!predict151(&w,view,turn,eye,eye,1,.5f,2048));
    assert(!predict151(&w,view,view,eye,eye,NAN,.5f,2048));
    puts("PASS: native and scaled identity, yaw, translation, edge clamp and camera cuts");
}
