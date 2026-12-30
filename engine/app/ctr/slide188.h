/* The shelf does not use a bottom background image, so its transition can
 * borrow the 320x240 plate allocation. Never borrow it from another menu. */
static struct {
    u64 start;
    int direction,offset;
    bool leaving;
} slide188;
static void start188(bool leaving) {
    slide188=(typeof(slide188)){0};
    if (!plates88 || !menu93_scene || !wide93_blit) return;
    if (leaving) home83(NULL);
    memcpy(plates88,page83,sizeof page83);
    plate88_index=-1;
    slide188.direction=tab83==ITEMS83?1:-1;
    slide188.leaving=leaving;
}
static void advance188(void) {
    if (!slide188.direction) return;
    u64 now=osGetTime();
    if (!slide188.start) slide188.start=now;
    float t=fminf(1,(now-slide188.start)/(slide188.leaving?200.f:250.f));
    t=t*t*(3-2*t);
    float home=slide188.leaving?t:1-t;
    slide188.offset=slide188.direction*(int)roundf(320*home);
    if (!slide188.offset && !slide188.leaving) slide188.direction=0;
}
static void top_slide188(void) {
    int x=slide188.offset;
    if (!x || !menu93_scene || !wide93_blit) return;
    batch84();
    /* Vertices are submitted from the same fenced stream as preview86.
     * The portrait framebuffer's Y axis points left in display space. */
    for (unsigned i=0;i<vertices84;i++) stream84->v[i].xyz[1]+=x/160.f;
    if (vertices84+4>MAX84*6) return;
    RwVertex *q=stream84->v+vertices84;
    for (int j=0;j<4;j++) {
        q[j]=wide93_blit->v[j];
        q[j].xyz[1]+=x/160.f-2*slide188.direction;
    }
    scene151_blit(wide93_active?wide93_top:screen.top,q,
                  menu93_low?wide93_blit->uv_low:wide93_blit->uv_full,NULL,0);
    vertices84+=4; start84=vertices84;
}
static void bottom_slide188(void) {
    int dx=slide188.offset;
    if (!dx || !plates88 || plate88_index!=-1) return;
    int n=abs(dx);
    if (dx>0) {
        memmove(page83,page83+n*240,(320-n)*480);
        memcpy(page83+(320-n)*240,plates88,n*480);
    } else {
        memmove(page83+n*240,page83,(320-n)*480);
        memcpy(page83,plates88+(320-n)*240,n*480);
    }
}
