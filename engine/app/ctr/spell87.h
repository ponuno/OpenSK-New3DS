// Only used when INVM could not supply a drawable sign. One soft A8 page,
// one additive pass; all positions are in the right-hand preview pane.
extern int ctr_magic_school(void);
static int plume87;
static void mist87(float x,float y,float w,float h,float angle,u32 rgb,float alpha) {
    if (alpha<1 || w<=0 || h<=0) return;
    float c=cosf(angle),s=sinf(angle);
    SwfQuad q={.u1=1,.v1=1,.rgba=rgb|((unsigned)fminf(255,alpha)<<24)};
    for (int i=0;i<4;i++) {
        float u=(i==1 || i==2)?w:-w,v=i>=2?h:-h;
        q.x[i]=(200+.68f*(x+c*u-s*v))*2.4f;
        q.y[i]=(64+.68f*(y+s*u+c*v))*544.f/240;
    }
    poly84(plume87,&q);
}
static void sign86(void) {
    if (!plume87) {
        u8 px[64*64];
        for (int i=0;i<4096;i++) {
            float x=(i%64-31.5f)/31.5f,y=(i/64-31.5f)/31.5f;
            float d=fmaxf(0,1-x*x-y*y);
            px[i]=(u8)(255*d*d*d);
        }
        plume87=image84(&(SwfImage){64,64,1,px});
        if (!plume87) return;
    }
    int school=ctr_magic_school();
    float t=loaded_frames84/30.f;
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE,GPU_ONE,GPU_ZERO);
    if (school==20) {
        // A bed of embers feeds independent tongues of fire. Each bends
        // with height; the white-hot parts stay near the base.
        mist87(0,24,90,90,0,0x001447ff,85);
        for (int j=0;j<13;j++) {
            float a=j*2.4f+spin86,base=35*cosf(a),z=sinf(a);
            float height=90+30*cosf(4*t+a)+24*z;
            for (int k=0;k<22;k++) {
                float u=k/22.f,v=1-u;
                float x=base*v+u*(16*sinf(6*u-4*t+a)+12*cosf(11*u-6*t));
                float y=40+z*11-height*u;
                float w=(10+4*z)*v+1;
                mist87(x,y,w,2*w,.35f*cosf(a+u*5-3*t),0x000721ff,32*v+7);
                if (u<.55f) mist87(x,y,w*.55f,w*1.6f,0,0x0038bfff,62*v*v);
            }
        }
        for (int i=0;i<49;i++) {
            float u=fmodf(i*.618f+t*(.4f+.05f*(i%6)),1);
            mist87(50*sinf(i*13.f+u)+7*cosf(u*5),52-151*u,1.7f,3.8f,.3f,0x003bafff,230*(1-u));
        }
    } else if (school==22) {
        // Restoration: a pulsing warm core with moving rays and rising motes.
        float pulse=1+.09f*sinf(t*4);
        mist87(0,0,90,94,0,0x0038a5ff,135);
        for (int i=0;i<32;i++) {
            float a=i*2.4f+t*.18f+spin86,r=(45+30*cosf(i*17+t*2))*pulse;
            mist87(0,0,3+i%6,r,a,0x0052caff,42);
        }
        mist87(0,0,34*pulse,34*pulse,0,0x0097efff,255);
        mist87(0,0,11,91,.02f,0x00b8ffff,145);
        mist87(0,0,74,3,0,0x00ccffff,185);
        for (int i=0;i<108;i++) {
            float u=fmodf(i*.618f+t*.33f,1),a=i*7+u*5+spin86;
            float x=(20+i%35)*cosf(a),y=76-152*u+8*sinf(a),b=220*sinf(u*M_PI);
            mist87(x,y,2,2+i%4,0,0x007adfff,b);
            if (!(i%5)) mist87(x,y,10,1,0,0x00afffff,b);
        }
    } else {
        // Powers and shouts: layered gusts unfurl from a turbulent centre.
        u32 cold=school==19?0x00ff65b6:school==21?0x00a5ff7c:0x00ffc078;
        mist87(0,0,87,87,0,cold,60);
        for (int j=0;j<9;j++) {
            float phase=t*1.4f+spin86+j*2.4f;
            for (int k=0;k<48;k++) {
                float u=k/48.f,a=phase+u*3.6f;
                float r=10+u*(44+14*sinf(phase*3))+6*sinf(9*u+t*4+j);
                float x=r*cosf(a),y=r*sinf(a)*cosf(tilt86+.5f*sinf(phase))+9*cosf(j+t*2+u*6);
                float opacity=(1-u)*(1+.45f*cosf(j+u*10));
                mist87(x,y,17,7+6*u,a+1.57f,cold,23*opacity);
                mist87(x,y,9,1.5f,a+1.28f,0x00ffe8cc,63*opacity);
            }
        }
    }
    batch84();
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
}
