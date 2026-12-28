/* Keep both sides of the wrap seam: u=0 and u=1 are distinct. */
static float cloud162[SKY_N][2];
static void dome162(void) {
    static const float z[]={-1.57f,-.04f,.18f,.72f,1.5707963f};
    for (int r=0;r<5;r++) for (int i=0;i<=32;i++) {
        unsigned n=r*33+i;
        float u=i/32.f,a=u*2*M_PI,h=z[r];
        fx->sky_uv[2*n]=u; fx->sky_uv[2*n+1]=.5f+h/M_PI;
        RwVertex *v=fx->sky+n;
        *v=(RwVertex){{4000*cosf(a)*cosf(h),4000*sinf(a)*cosf(h),4000*sinf(h)},{1,1,1,1}};
        float dz=v->xyz[2]*(1.f/4000.f),den=(dz>0.f?dz:0.f)+.15f;
        for (int k=0;k<2;k++) cloud162[n][k]=v->xyz[k]*(1.f/4000.f)/den*.25f;
    }
    unsigned n=0;
    for (int r=0;r<4;r++) for (int i=0;i<32;i++) {
        unsigned a=r*33+i;
        const u16 quad[]={a,a+1,a+33,a+33,a+1,a+34};
        memcpy(fx->dome+n,quad,sizeof quad);
        n+=6;
    }
}
