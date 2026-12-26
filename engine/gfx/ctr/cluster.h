#pragma once

// Keep index order and all vertex data intact. Adjacent surviving clusters
// are submitted as a single DrawElements call against the original buffer.
enum { RW_CLUSTER_INDICES=32*3, RW_SPLIT_LIMIT=256 };
typedef struct { float lo[3],hi[3]; } ClusterBox;
typedef struct {
    ClusterBox *boxes;
    u32 offset,first,done,total;
} ClusterCache;
typedef struct { float x,y,z,d; int ix,iy,iz; } ClipPlane;
static ClipPlane clip_planes[5];
static unsigned culled_tris,extra_splits;

static void clusters_clear(ClusterCache *cache) {
    free(cache->boxes);
    *cache=(ClusterCache){0};
}

static void clusters_begin(ClusterCache *cache,const u8 *data,RwRange range) {
    clusters_clear(cache);
    for (u32 j=0;j<range.draws;++j) {
        const RwDraw *d=(const RwDraw *)data;
        cache->total+=(d->indices+RW_CLUSTER_INDICES-1)/RW_CLUSTER_INDICES;
        data+=d->length;
    }
    if (cache->total) cache->boxes=malloc(cache->total*sizeof(ClusterBox));
}

// Run only on a validated, complete page. An unfinished cache falls back
// to the original whole-draw path; it never delays visibility of a page.
static void clusters_step(ClusterCache *c,const u8 *data,u64 deadline) {
    if (!c->boxes) return;
    while (c->done<c->total && svcGetSystemTick()<deadline) {
        const RwDraw *d=(const RwDraw *)(data+c->offset);
        const RwVertex *v=(const RwVertex *)(d+1);
        const u16 *idx=(const u16 *)((const u8 *)v+d->vertices*sizeof(RwPoint));
        u32 end=c->first+RW_CLUSTER_INDICES;
        if (end>d->indices) end=d->indices;
        const float *p=v[idx[c->first]].xyz;
        ClusterBox b={{p[0],p[1],p[2]},{p[0],p[1],p[2]}};
        for (u32 i=c->first+1;i<end;++i) {
            p=v[idx[i]].xyz;
            for (int k=0;k<3;++k) {
                if (p[k]<b.lo[k]) b.lo[k]=p[k];
                if (p[k]>b.hi[k]) b.hi[k]=p[k];
            }
        }
        c->boxes[c->done++]=b;
        c->first=end;
        if (end==d->indices) { c->offset+=d->length; c->first=0; }
    }
}

static void cluster_plane(int i,C3D_FVec eye,C3D_FVec n,float bias) {
    clip_planes[i]=(ClipPlane){n.x,n.y,n.z,bias-FVec3_Dot(n,eye),n.x>=0,n.y>=0,n.z>=0};
}
static void clusters_view(C3D_FVec eye,C3D_FVec forward,C3D_FVec right,C3D_FVec up) {
    // Outward tolerance for raster edge rounding. Deliberately omit the
    // far plane: distance policy stays at the original parent draw level.
    C3D_FVec x=FVec3_Scale(forward,1.066f),y=FVec3_Scale(forward,.640f);
    cluster_plane(0,eye,forward,-10.f);
    cluster_plane(1,eye,FVec3_Add(x,right),2);
    cluster_plane(2,eye,FVec3_Subtract(x,right),2);
    cluster_plane(3,eye,FVec3_Add(y,up),2);
    cluster_plane(4,eye,FVec3_Subtract(y,up),2);
    culled_tris=extra_splits=0;
}
static bool cluster_visible(const ClusterBox *b) {
    for (int i=0;i<5;++i) {
        const ClipPlane *p=clip_planes+i;
        float x=p->ix ? b->hi[0]:b->lo[0];
        float y=p->iy ? b->hi[1]:b->lo[1];
        float z=p->iz ? b->hi[2]:b->lo[2];
        if (p->x*x+p->y*y+p->z*z+p->d<0) return false;
    }
    return true;
}
