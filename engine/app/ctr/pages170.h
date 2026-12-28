#pragma once
/* PG1C lives between the ordinary material and vertex tables. The OSKM
 * indices are already local, so we only need one GPU copy per residency. */
typedef struct { s16 xyz[4]; u8 rgba[4]; s16 uv[2]; } Vertex170;
_Static_assert(sizeof(Vertex170)==16,"PG1C stride");
static struct {
    u32 mesh,sub,offset,first,len;
    float dir[3],world[12];
} tags170[256];
static unsigned used170,hits170,loads170,draws170,indices170,resets170;
static void reset170(void) {
    memset(tags170,0,sizeof tags170);
    used170=0;
}
static bool resident170(ModelChoice *p,const float *dir) {
    const OskDrawItem *d=p->item;
    const u8 *base=(const void *)(uintptr_t)d->mesh;
    const OskMeshHeader *h=(const void *)base;
    if ((h->flags&~OSK_MESH_F_LODS) || h->reserved[1] || !d->world ||
        d->pass!=OSK_PASS_OPAQUE || d->submesh>=h->submesh_count) return false;
    const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
    unsigned n=s->vertex_count,len=p->range.index_count,first=p->range.index_first;
    unsigned at=(h->material_offset+h->material_count*sizeof(OskMaterial)+15)&~15u;
    /* index_count covers only the base LOD. The remaining spans precede OSKD. */
    unsigned capacity=h->index_count;
    if (h->flags&OSK_MESH_F_LODS) {
        if (h->reserved[0]<h->index_offset) return false;
        capacity=(h->reserved[0]-h->index_offset)/2;
    }
    if (!n || !len || n>4096 || len>32768 || first>capacity || len>capacity-first ||
        (p->mask && len>=GROUP_INDICES*4) ||
        (at&15) || at<h->material_offset || at>h->vertex_offset ||
        h->vertex_offset-at<4u+4u*h->submesh_count || memcmp(base+at,"PG1C",4)) return false;
    unsigned off;
    memcpy(&off,base+at+4+4*d->submesh,4);
    if ((off&15) || off<4u+4u*h->submesh_count || off>h->vertex_offset-at ||
        n*16>h->vertex_offset-at-off) return false;
    const float *w=d->world;
    unsigned t=((d->mesh>>6)+d->submesh*31)&255;
    /* Same transform and world-space sun tolerance as claim_part. Testing
     * the transformed direction bitwise misses even on a stationary mesh. */
    if (tags170[t].mesh==d->mesh && tags170[t].sub==d->submesh &&
        tags170[t].first==first && tags170[t].len==len &&
        !memcmp(tags170[t].world,w,sizeof tags170[t].world) &&
        fabsf(tags170[t].dir[0]-dir[0])<.003f &&
        fabsf(tags170[t].dir[1]-dir[1])<.003f &&
        fabsf(tags170[t].dir[2]-dir[2])<.003f) {
        p->slot=1024+tags170[t].offset;
        hits170++;
        return true;
    }
    unsigned size=(n*16+len*2+127)&~127u;
    if (size>POOL170-used170) return false;
    float sun[3];
    for (int k=0;k<3;k++) sun[k]=(w[k]*dir[0]+w[k+4]*dir[1]+w[k+8]*dir[2])/127.f;
    Vertex170 *dst=(void *)(pool170+used170);
    memcpy(dst,base+at+off,n*16);
    const OskMaterial *mat=(const OskMaterial *)(base+h->material_offset)+s->material;
    const u8 *src=base+h->vertex_offset+s->vertex_first*h->vertex_stride;
    for (unsigned j=0;j<n;j++,src+=h->vertex_stride) {
        const s8 *normal=(const s8 *)(src+8);
        float dot=0;
        for (int k=0;k<3;k++) dot+=normal[k]*sun[k];
        float light=light95_model(dot,src[11]);
        for (int k=0;k<3;k++) dst[j].rgba[k]=(u8)(src[16+k]*light+.5f);
        dst[j].rgba[3]=(mat->flags&OSK_MAT_VERTEX_ALPHA)?src[19]:255;
    }
    memcpy(dst+n,base+h->index_offset+2*first,len*2);
    GSPGPU_FlushDataCache(dst,size);
    tags170[t].mesh=d->mesh;
    tags170[t].sub=d->submesh;
    tags170[t].first=first;
    tags170[t].len=len;
    memcpy(tags170[t].dir,dir,sizeof tags170[t].dir);
    memcpy(tags170[t].world,w,sizeof tags170[t].world);
    tags170[t].offset=used170;
    p->slot=1024+used170;
    used170+=size;
    loads170++;
    return true;
}
