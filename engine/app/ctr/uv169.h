#pragma once
/* Both axes share a power of two. Bound transformed coordinates before
 * the two consumers start, so every span of a part uses the same scale. */
static float scale169(const u8 *src,unsigned n,unsigned stride,const OskMaterial *m) {
    unsigned top=0;
    for (unsigned j=0;j<n;j++,src+=stride) {
        const u16 *uv=(const u16 *)(src+12);
        for (int k=0;k<2;k++) {
            unsigned bits=uv[k]&32767;
            if (bits>top && bits<0x7c00) top=bits;
        }
    }
    float mag=model_uv(top),limit=0;
    for (int k=0;k<2;k++) {
        float bound=mag*fabsf(m->uv_scale[k])+fabsf(m->uv_offset[k])+k;
        if (bound>limit) limit=bound;
    }
    /* A single extreme half must not reduce precision for the entire part. */
    return limit*2048.f<=32766.f ? 2048.f : 1.f;
}
static inline void store169(void *base,unsigned j,float u,float v,float scale) {
    if (!uv169 || scale==1.f) {
        float *p=(float *)base+2*j;
        p[0]=u; p[1]=v;
    } else {
        s16 *p=(s16 *)base+4*j;
        float coords[2]={u*scale,v*scale};
        for (int k=0;k<2;k++) {
            float f=coords[k];
            p[k]=(f>=-32767.f && f<=32767.f)?(s16)(f+(f<0?-.5f:.5f)):0;
        }
    }
}
