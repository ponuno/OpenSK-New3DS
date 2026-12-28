#pragma once
/* Only CPU staging. Each job owns its rows and (on a packed-cache miss)
 * its vertices. No access to Citro3D state or mutable stamp tables. */
typedef struct {
    C3D_FVec *rows;
    const float *bones,*world,*eye;
    const u8 *remap,*src;
    const OskMeshHeader *mesh;
    const Skin95Ref *refs;
    float (*out)[3];
    u8 (*extra)[4];
    unsigned pal,count;
} Job173;

static void pack173(float out[][3],u8 extra[][4],const u8 *src,unsigned stride,
                    const Skin95Ref *refs,unsigned count,unsigned pal) {
    if (refs) {
        for (unsigned j=0;j<count;j++) {
            const Skin95Ref *ref=refs+j;
            u8 *dst=(u8 *)out[j];
            memcpy(dst,src+ref->source*stride,8);
            dst[8]=3*ref->bone[0];
            dst[9]=ref->weight[1]?3*ref->bone[1]:dst[8];
            dst[10]=ref->weight[0];
            dst[11]=ref->weight[1];
        }
    } else for (unsigned j=0;j<count;j++) {
        const u8 *v=src+j*stride;
        u8 *dst=(u8 *)out[j];
        memcpy(dst,v,8);
        for (unsigned k=0;k<4;k++) {
            u8 *pair=k<2?dst+8:extra[j];
            pair[k&1]=v[24+k]<pal?3*v[24+k]:0;
            pair[2+(k&1)]=v[28+k];
        }
    }
}

static void prepare173(const Job173 *job) {
    const float *w=job->world,*s=job->mesh->pos_scale,*bias=job->mesh->pos_bias;
    C3D_FVec *row=job->rows;
    for (unsigned j=0;j<job->pal;j++) {
        const float *b=job->bones+12*(job->remap?job->remap[j]:j);
        for (int r=0;r<3;r++) {
            const float *a=w+4*r;
            float p[4];
            for (int k=0;k<4;k++)
                p[k]=a[0]*b[k]+a[1]*b[4+k]+a[2]*b[8+k]+(k==3?a[3]-job->eye[r]:0.f);
            *row++=FVec4_New(p[0]*s[0],p[1]*s[1],p[2]*s[2],
                              p[3]+p[0]*bias[0]+p[1]*bias[1]+p[2]*bias[2]);
        }
    }
    if (job->count) pack173(job->out,job->extra,job->src,job->mesh->vertex_stride,
                            job->refs,job->count,job->pal);
}
