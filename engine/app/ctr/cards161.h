/* Build both ends of the card buffer while Core 3 prepares the near meshes.
 * The bridge uses the current frame only. Filter in encounter order, moving
 * each survivor towards its own end, never across an unprocessed card. */
typedef struct { int key,slot; float radius,d2; bool back; } Card161;
static Card161 pending161[HZ_BATCH];
static unsigned lists161,cards161,moves161,early161;

static bool covered161(int k,float radius,float d2) {
    const HzRef *r=hz_refs+k;
    struct HzBridge *bridge=hz_bridge+k;
    bool present=lod_present(r->x,r->y,bridge->z,radius);
    if (bridge->last && (bridge->last>>1)==epoch-1 && (bridge->last&1)!=present) {
        if (present) lod_to3d++; else lod_to2d++;
    }
    bridge->last=(epoch<<1)|present;
    if (present) lod_matched++;
    else if (d2<(5800+r->radius)*(5800+r->radius)) lod_fallback++;
    return present;
}

static void resolve161(int *count,int *front) {
    join149();
    lists161++;
    cards161+=*count;
    int n=0,large=0,stride=hz_blend?16:8;
    for (int i=0;i<*count;i++) {
        const Card161 *c=pending161+i;
        if (covered161(c->key,c->radius,c->d2)) continue;
        int dst=c->back?HZ_BATCH-1-(n-large):large++;
        if (dst!=c->slot) {
            memcpy(hz_quads+4*dst,hz_quads+4*c->slot,4*sizeof *hz_quads);
            memcpy(hz_uv+stride*dst,hz_uv+stride*c->slot,stride*sizeof *hz_uv);
            moves161++;
        }
        if (hz_refs[c->key].tree) hz_trees++; else hz_buildings++;
        n++;
    }
    *count=n;
    *front=large;
}
