/* Only fresh, non-instanced spans in the reserved arena. The geometry
   worker owns allocation, visibility and packet order throughout. */
#include <stdatomic.h>
enum { CHUNK156=256, MAX156=MODEL_PARTS+CAP/CHUNK156 };
typedef struct {
    const OskMeshHeader *h;
    const OskMaterial *mat;
    const float *world;
    const u8 *src;
    unsigned offset,count;
    float scale;
} Span156;
static struct {
    LightEvent ready,done;
    atomic_uint next;
    Span156 spans[MAX156];
    unsigned count;
    const float *sun;
    ModelFrame *dst;
    unsigned frames,mainFrames,mainVertices,workerVertices;
    u64 elapsed,mainTicks;
} work156;

static void reset156(void) {
    LightEvent_Init(&work156.ready,RESET_ONESHOT);
    LightEvent_Init(&work156.done,RESET_ONESHOT);
    atomic_store_explicit(&work156.next,0,memory_order_relaxed);
    work156.count=0;
}

/* Preserve the scalar operation order, including half UVs and vertex alpha.
   The optional mutable light cache is only used on the serial path. */
static void fresh156(const Span156 *p,ModelFrame *dst,const float *dir) {
    const OskMeshHeader *h=p->h;
    const OskMaterial *mat=p->mat;
    const float *w=p->world;
    float sun[3];
    for (int k=0;k<3;k++)
        sun[k]=(w[k]*dir[0]+w[k+4]*dir[1]+w[k+8]*dir[2])/127.f;
    const u8 *src=p->src;
    for (unsigned j=0;j<p->count;j++,src+=h->vertex_stride) {
        WorldVertex96 *v=dst->v+p->offset+j;
        const s16 *q=(const s16 *)src;
        float xyz[3];
        for (int k=0;k<3;k++) xyz[k]=q[k]*h->pos_scale[k]+h->pos_bias[k];
        for (int k=0;k<3;k++) {
            const float *r=w+4*k;
            v->xyz[k]=r[0]*xyz[0]+r[1]*xyz[1]+r[2]*xyz[2]+r[3];
        }
        const s8 *normal=(const s8 *)(src+8);
        float dot=0;
        for (int k=0;k<3;k++) dot+=normal[k]*sun[k];
        float light=light95_model(dot,src[11]);
        for (int k=0;k<3;k++) v->rgba[k]=(u8)(src[16+k]*light+.5f);
#ifdef OSK_CTR
        if (rgb168) apply168(v->rgba,sample168(v->xyz[0],v->xyz[1],v->xyz[2]));
#endif
        v->rgba[3]=(mat->flags&OSK_MAT_VERTEX_ALPHA)?src[19]:255;
        float uv[2];
        for (int k=0;k<2;k++)
            uv[k]=model_uv(((const u16 *)src)[6+k])*mat->uv_scale[k]+mat->uv_offset[k];
        store169(dst->uv,p->offset+j,uv[0],1.f-uv[1],p->scale);
    }
}

static unsigned consume156(unsigned *vertices) {
    unsigned taken=0;
    for (;;) {
        unsigned i=atomic_fetch_add_explicit(&work156.next,1,memory_order_relaxed);
        if (i>=work156.count) return taken;
        const Span156 *p=work156.spans+i;
        fresh156(p,work156.dst,work156.sun);
        *vertices+=p->count;
        taken++;
    }
}

/* Called after the GPU fence is signalled and sky commands are built.
   The worker never waits for a helper that didn't claim a chunk. */
static void help156(void) {
    LightEvent_Wait(&work156.ready);
    if (!work156.count) return;
    u64 start=svcGetSystemTick();
    if (consume156(&work156.mainVertices)) {
        work156.mainFrames++;
        work156.mainTicks+=svcGetSystemTick()-start;
        LightEvent_Signal(&work156.done);
    }
}

static void dispatch156(ModelFrame *dst,const float *sun) {
    work156.dst=dst;
    work156.sun=sun;
    LightEvent_Signal(&work156.ready);
    if (consume156(&work156.workerVertices)!=work156.count)
        LightEvent_Wait(&work156.done);
    work156.frames++;
}
