#pragma once
#include <math.h>
#include <stdbool.h>

/* The camera basis is right, up, back. Predict a fraction of the last
 * camera step, then inverse-map output rays to the current scene texture.
 * The top target is tilted: clip X is up and clip Y is left. */
typedef struct {
    float basis[3][3],shift[3],tx,ty;
} Warp151;

static bool predict151(Warp151 *w,const float *last,const float *now,
                       const float *eye0,const float *eye,float fov,float fraction,float depth) {
    if (!(fov>.1f && fov<2.9f && fraction>0 && fraction<=.5f && depth>0)) return false;
    w->ty=tanf(fov*.5f);
    w->tx=w->ty*(5.f/3);
    for (int i=0;i<3;i++) {
        float shift=0;
        for (int k=0;k<3;k++) shift+=now[i*4+k]*(eye[k]-eye0[k]);
        if (!(fabsf(shift)<96)) return false;
        w->shift[i]=shift*fraction/depth;
        for (int j=0;j<3;j++) {
            float dot=0;
            for (int k=0;k<3;k++) dot+=now[i*4+k]*last[j*4+k];
            if (!isfinite(dot) || (i==j && dot<.992f)) return false;
            w->basis[i][j]=(i==j?1.f+fraction:0)-fraction*dot;
        }
    }
    return true;
}

static bool sample151(const Warp151 *w,float x,float y,float *uv,int width,int height) {
    float d[3];
    for (int i=0;i<3;i++)
        d[i]=w->shift[i]-y*w->tx*w->basis[i][0]+x*w->ty*w->basis[i][1]-w->basis[i][2];
    if (!(d[2]<-.75f)) return false;
    float u=-d[1]/(w->ty*d[2]),v=d[0]/(w->tx*d[2]);
    if (!(fabsf(u-x)<.13f && fabsf(v-y)<.09f)) return false;
    /* Clamp only the uncovered strip; never sample padding or zoom the scene. */
    uv[0]=(.5f+(height-1)*.5f*(1+fminf(1,fmaxf(-1,u))))/256;
    uv[1]=(512-width+.5f+(width-1)*.5f*(1+fminf(1,fmaxf(-1,v))))/512;
    return true;
}
