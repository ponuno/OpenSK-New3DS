/* One outstanding job. The game thread
 * owns Citro3D, streaming and the map cache. The worker reads pinned textures
 * and writes the inactive skin bank. Join before any draw or next tick. */
static unsigned collect111(const OskAppFrame *f,float tx,float ty);
static struct {
    Thread thread;
    LightEvent start,done;
    const OskAppFrame *frame;
    bool collect;
    float tx,ty;
    unsigned count;
} worker109;
static void skin_thread109(void *unused) {
    (void)unused;
    for (;;) {
        LightEvent_Wait(&worker109.start);
        if (!worker109.frame) return;
        if (worker109.collect) worker109.count=collect111(worker109.frame,worker109.tx,worker109.ty);
        else skin_stage105(worker109.frame);
        LightEvent_Signal(&worker109.done);
    }
}
static bool start_collect111(const OskAppFrame *f,float tx,float ty) {
    if (!parallel111 || !worker109.thread || f->draws.count<96 || omit107==NO_STATIC107) return false;
    worker109.frame=f;
    worker109.tx=tx;
    worker109.ty=ty;
    worker109.collect=true;
    LightEvent_Signal(&worker109.start);
    return true;
}
static bool start_skin109(const OskAppFrame *f) {
    if (!(flags109&CORE109) && (!parallel111 || dyn_skin_count<32)) return false;
    if (!worker109.thread || !dyn_skin_count) return false;
    /* Animated FX palette misses can read map_scratch96. Keep these serial. */
    for (unsigned i=0;i<dyn_skin_count;i++) {
        const OskDrawItem *d=dyn_skin[i].d;
        const u8 *base=(const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h=(const void *)base;
        const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
        const OskMaterial *m=(const OskMaterial *)(base+h->material_offset)+s->material;
        if (m->flags&(OSK_MAT_PALETTE_COLOR|OSK_MAT_PALETTE_ALPHA)) return false;
    }
    worker109.collect=false;
    worker109.frame=f;
    LightEvent_Signal(&worker109.start);
    return true;
}
static bool init_worker109(void) {
    LightEvent_Init(&worker109.start,RESET_ONESHOT);
    LightEvent_Init(&worker109.done,RESET_ONESHOT);
    worker109.thread=threadCreate(skin_thread109,NULL,32768,0x35,2,false);
    return worker109.thread!=NULL;
}
static void stop_worker109(void) {
    if (!worker109.thread) return;
    worker109.frame=NULL;
    LightEvent_Signal(&worker109.start);
    threadJoin(worker109.thread,UINT64_MAX);
    threadFree(worker109.thread);
    worker109.thread=NULL;
}
