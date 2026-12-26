/* Only for the nearby 17x17 terrain tiles. Keep the cached vertices intact.
 * The first pass rejects triangles wholly outside one frustum plane. Clip
 * straddlers to just behind the hardware near plane, leaving final rounding
 * to PICA. Overflow falls back to the original tile, never a partial mesh. */
enum { EXTRA109=192, TILES109=4 };
typedef struct {
    WorldVertex96 v[LAND_NV+EXTRA109];
    float uv[LAND_NV+EXTRA109][2];
    u16 idx[LAND_NI+3*EXTRA109];
} Tile109;
static Tile109 *tiles109;
static unsigned clip_tile109(Tile109 *out,const LandBatch *src,const u16 *idx,
                             unsigned *cuts,unsigned *removed) {
    float depth[LAND_NV];
    u8 mask[LAND_NV];
    for (unsigned i=0;i<LAND_NV;i++) {
        const float *p=src->v[i].xyz;
        unsigned bits=0;
        for (unsigned j=0;j<5;j++) {
            const float *a=planes[j];
            float d=a[0]*p[0]+a[1]*p[1]+a[2]*p[2]+a[3];
            if (!j) depth[i]=d-=13.f; /* clip_view adds 2; exterior near is 12 */
            if (d<0) bits|=1u<<j;
        }
        mask[i]=bits;
    }
    unsigned nv=LAND_NV,ni=0,dropped=0,split=0;
    for (unsigned j=0;j<LAND_NI;j+=3) {
        const u16 *t=idx+j;
        if (mask[t[0]]&mask[t[1]]&mask[t[2]]) { dropped++; continue; }
        if (!((mask[t[0]]|mask[t[1]]|mask[t[2]])&1)) {
            memcpy(out->idx+ni,t,6); ni+=3;
            continue;
        }
        if (nv+2>LAND_NV+EXTRA109) return 0;
        u16 poly[4];
        unsigned count=0;
        for (unsigned k=0;k<3;k++) {
            unsigned a=t[k],b=t[(k+1)%3];
            if (depth[a]>=0) poly[count++]=a;
            if ((depth[a]<0)==(depth[b]<0)) continue;
            /* Same arithmetic on both sides of a shared edge. */
            if (depth[a]<0) { unsigned tmp=a; a=b; b=tmp; }
            float f=depth[a]/(depth[a]-depth[b]);
            for (int l=0;l<3;l++) {
                float x=src->v[a].xyz[l];
                out->v[nv].xyz[l]=x+f*(src->v[b].xyz[l]-x);
            }
            for (int l=0;l<2;l++) {
                float x=src->uv[a][l];
                out->uv[nv][l]=x+f*(src->uv[b][l]-x);
            }
            for (int l=0;l<4;l++) {
                float x=src->v[a].rgba[l];
                out->v[nv].rgba[l]=(u8)(x+f*(src->v[b].rgba[l]-x)+.5f);
            }
            poly[count++]=nv++;
        }
        for (unsigned k=2;k<count;k++) {
            out->idx[ni++]=poly[0]; out->idx[ni++]=poly[k-1]; out->idx[ni++]=poly[k];
        }
        split++;
    }
    if (!ni || (!split && !dropped)) return 0;
    memcpy(out->v,src->v,sizeof src->v);
    memcpy(out->uv,src->uv,sizeof src->uv);
    *cuts+=split;
    *removed+=dropped;
    return ni;
}
