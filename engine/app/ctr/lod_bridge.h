// The old octahedral atlas has no FormIDs. Both converters use the transformed
// AABB midpoint and enclosing radius. Match those, not nearby object origins.
typedef struct { float x,y,z,r; unsigned next; } LodSphere;
static LodSphere lod_spheres[MODEL_PARTS+1];
static unsigned lod_heads[512],lod_count;
static unsigned lod_fallback,lod_matched,lod_to3d,lod_to2d;
static void lod_begin(void) {
    memset(lod_heads,0,sizeof lod_heads);
    lod_count=0;
}
static unsigned lod_hash(int x,int y) {
    return ((unsigned)x*73u^(unsigned)y*151u)&511;
}
static void lod_record(const OskMeshHeader *h,const float *w,float scale2) {
    const float *p=h->sphere;
    float r2=p[3]*p[3]*scale2;
    if (lod_count>=MODEL_PARTS || r2<=0.f) return;
    float x=w[0]*p[0]+w[1]*p[1]+w[2]*p[2]+w[3];
    float y=w[4]*p[0]+w[5]*p[1]+w[6]*p[2]+w[7];
    float z=w[8]*p[0]+w[9]*p[1]+w[10]*p[2]+w[11];
    unsigned key=lod_hash((int)floorf(x/256),(int)floorf(y/256));
    lod_spheres[++lod_count]=(LodSphere){x,y,z,sqrtf(r2),lod_heads[key]};
    lod_heads[key]=lod_count;
}
static bool lod_present(float x,float y,float z,float r) {
    float tolerance=4.f+.025f*r;
    int right=(int)floorf((x+tolerance)/256),top=(int)floorf((y+tolerance)/256);
    for (int j=(int)floorf((y-tolerance)/256);j<=top;j++)
    for (int i=(int)floorf((x-tolerance)/256);i<=right;i++)
    for (unsigned k=lod_heads[lod_hash(i,j)];k;k=lod_spheres[k].next) {
        const LodSphere *s=lod_spheres+k;
        float dx=s->x-x,dy=s->y-y,dz=s->z-z;
        if (dx*dx+dy*dy+dz*dz<=tolerance*tolerance && fabsf(s->r-r)<=tolerance) return true;
    }
    return false;
}
