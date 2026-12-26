// Test 37 cluster.h, adapted to the transformed vertex cache and dynamic FOV.
enum { GROUP_INDICES=96, BOX_CAP=16384 };
typedef struct { float corner[2][3]; } ClipBox;
static unsigned support[5][3];
static ClipBox boxes[BOX_CAP];
static unsigned box_cursor,base_tri,lod_saved,clip_saved;
static bool detail_only;
static float planes[5][4];

static void clip_view(const OskFrameView *view,float tx,float ty) {
    const float *v=view->view;
    for (int i=0;i<5;i++) {
        float *p=planes[i];
        p[3]=2;
        for (int k=0;k<3;k++) {
            p[k]=-v[8+k]*(i==0?1:i<3?tx:ty);
            if (i) p[k]+=(i&1?1:-1)*v[(i<3?0:4)+k];
            support[i][k]=p[k]>=0;
            p[3]-=p[k]*view->cam_pos[k];
        }
    }
}
static bool box_visible(const ClipBox *b,unsigned mask) {
    while (mask) {
        int i=31-__builtin_clz(mask);
        mask^=1u<<i;
        const float *p=planes[i];
        const unsigned *s=support[i];
        float d=p[3]+p[0]*b->corner[s[0]][0]+p[1]*b->corner[s[1]][1]+p[2]*b->corner[s[2]][2];
        if (d<0) return false;
    }
    return true;
}
static void build_boxes(ClipBox *out,const WorldVertex96 *v,const u16 *idx,unsigned count) {
    for (unsigned j=0;j<count;j+=GROUP_INDICES,out++) {
        memcpy(out->corner[0],v[idx[j]].xyz,sizeof out->corner[0]);
        memcpy(out->corner[1],out->corner[0],sizeof out->corner[1]);
        for (unsigned t=j+1;t<count && t<j+GROUP_INDICES;t++) {
            const float *x=v[idx[t]].xyz;
            for (int k=0;k<3;k++) {
                if (x[k]<out->corner[0][k]) out->corner[0][k]=x[k];
                if (x[k]>out->corner[1][k]) out->corner[1][k]=x[k];
            }
        }
    }
}
static OskMeshLodRange detail_range(const OskMeshHeader *h,const OskSubmesh *s,
                                    const OskDrawItem *d,float distance2,float scale2,float proj,bool interior) {
    OskMeshLodRange full={s->index_first,s->index_count};
    if (detail_only || !(h->flags&OSK_MESH_F_LODS) || !d->world) return full;
    const OskMeshLodTable *table=(const void *)((const u8 *)h+h->reserved[0]);
    if (table->magic!=OSK_MESH_LOD_MAGIC || table->submesh_count!=h->submesh_count ||
        table->level_count>OSK_MESH_MAX_LODS) return full;
    // Reuse the per-part world sphere from visibility selection. A building
    // can surround the camera even when a particular facade is far away.
    float scale=sqrtf(scale2),near=sqrtf(distance2)-scale*s->sphere[3];
    if (near<256) return full;
    // Measure to the near edge, not the origin: a nearby facade still
    // gets full detail even if the building extends far into the scene.
    float tolerance=1.5f;
    if (!interior && near>512.f) {
        float t=fminf(1.f,(near-512.f)/1536.f);
        tolerance+=2.5f*t*t*(3.f-2.f*t);
    }
    const OskMeshLodRange *ranges=(const void *)(table+1);
    for (int l=table->level_count-1;l>=0;l--) {
        OskMeshLodRange r=ranges[l*h->submesh_count+d->submesh];
        if (r.index_count && r.index_count<full.index_count && table->error[l]*scale*proj<=near*tolerance)
            return r;
    }
    return full;
}
