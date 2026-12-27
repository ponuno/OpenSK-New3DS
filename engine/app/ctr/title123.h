/* Render over the first live MQ101 frames, after upscaling and before subtitles.
 * aim83 runs after the frame fence; release the temporary batch there too. */
static struct {
    bool active;
    u64 tick;
    unsigned ms;
    C3D_Tex mask;
    struct TitleBatch123 {RwVertex v[8]; float uv[16];} *batch;
} title123;

static void title123_start(bool enable) {
    title123.active=enable;
    title123.tick=0;
    title123.ms=0;
}
static void title123_free(void) {
    if (title123.mask.data) C3D_TexDelete(&title123.mask);
    if (title123.batch) linearFree(title123.batch);
    memset(&title123,0,sizeof title123);
}
static bool title123_init(void) {
    static const u8 runs[]={
#include "title123.inc"
    };
    title123.batch=linearAlloc(sizeof *title123.batch);
    if (!title123.batch || !C3D_TexInit(&title123.mask,256,64,GPU_A8)) {
        title123_free();
        return false;
    }
    u8 *pixels=title123.mask.data;
    memset(pixels,0,title123.mask.size);
    const u8 *p=runs;
    for (unsigned y=0;y<64;y++) {
        while (p[1]) {
            unsigned x=p[0],n=p[1];
            p+=2;
            for (unsigned i=0;i<n;i++)
                pixels[tile84(x+i,y,256)]=17*((p[i/2]>>(4*(i&1)))&15);
            p+=(n+1)/2;
        }
        p+=2;
    }
    C3D_TexSetFilter(&title123.mask,GPU_LINEAR,GPU_LINEAR);
    C3D_TexFlush(&title123.mask);
    OSK_LOGI("CTR123 opening start");
    return true;
}
static float ease123(float t) {
    return t<=0?0:t>=1?1:t*t*(3-2*t);
}
static bool title123_draw(void) {
    if (!title123.active) {
        if (title123.batch) title123_free();
        return false;
    }
    if (!title123.batch && !title123_init()) return false;
    u64 now=svcGetSystemTick();
    if (title123.tick) {
        /* Don't skip the reveal after a pause or HOME suspension. */
        u64 dt=(now-title123.tick)*1000/SYSCLOCK_ARM11;
        title123.ms+=dt>100?100:(unsigned)dt;
    }
    title123.tick=now;
    float t=title123.ms*.001f;
    if (t>=5.2f) {
        title123_free();
        OSK_LOGI("CTR123 opening complete");
        return false;
    }
    float black=1-ease123((t-2.6f)/2.6f);
    float ink=ease123((t-.35f)/1.1f)*(1-ease123((t-3.1f)/1.35f));
    float drop=18*(1-ease123((t-.25f)/1.65f));
    struct TitleBatch123 *b=title123.batch;
    for (int k=0;k<4;k++) {
        float x=k&1?-1:1,y=k&2?-1:1;
        b->v[k]=(RwVertex){{y,x,-.5f},{0,0,0,black}};
        b->v[4+k]=(RwVertex){{(y*32+drop)/120,x*.64f,-.5f},{1,.975f,.91f,ink}};
        b->uv[2*k]=b->uv[8+2*k]=(k&1)?1:0;
        b->uv[2*k+1]=b->uv[9+2*k]=(k&2)?0:1;
    }
    GSPGPU_FlushDataCache(b,sizeof *b);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
    buffers(b->v,b->uv);
    C3D_DrawArrays(GPU_TRIANGLE_STRIP,0,4);
    if (ink>0) {
        C3D_TexBind(0,&title123.mask);
        C3D_TexEnv *env=C3D_GetTexEnv(0);
        C3D_TexEnvSrc(env,C3D_Alpha,GPU_TEXTURE0,GPU_PRIMARY_COLOR,0);
        C3D_TexEnvFunc(env,C3D_Alpha,GPU_MODULATE);
        C3D_DrawArrays(GPU_TRIANGLE_STRIP,4,4);
    }
    return true;
}
