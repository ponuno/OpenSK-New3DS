// Menu FX share the geometry stream, but their dependent palette reads are
// baked by magic88.py. Keep only the active sign's pages in linear memory.
typedef struct {
    u64 diffuse,palette;
    u32 flags,row;
    u16 w,h;
    u32 offset;
    C3D_Tex tex;
} Fx88;
static Fx88 fx88[128];
static unsigned nfx88,sprites88,missing88;
static u32 sign88;
static FILE *file88;
static void release88(void) {
    for (unsigned i=0;i<nfx88;i++) if (fx88[i].tex.data) {
        C3D_TexDelete(&fx88[i].tex);
        fx88[i].tex=(C3D_Tex){0};
    }
    sign88=0;
}
static void close_fx88(void) {
    release88();
    if (file88) fclose(file88);
    file88=NULL;
    nfx88=0;
}
static void open_fx88(void) {
    file88=fopen("sdmc:/3ds/OpenSK58/magic88.bin","rb");
    if (!file88) return;
    unsigned count=0;
    if (fread(&count,4,1,file88)!=1 || count>128) goto bad;
    for (unsigned i=0;i<count;i++) {
        Fx88 *f=fx88+i;
        if (fread(f,28,1,file88)!=1 || f->w<8 || f->h<8 || f->w>256 || f->h>256 ||
            (f->w&(f->w-1)) || (f->h&(f->h-1))) goto bad;
        f->offset=ftell(file88);
        if (fseek(file88,2*f->w*f->h,SEEK_CUR)) goto bad;
    }
    nfx88=count;
    return;
bad:
    close_fx88();
}
static C3D_Tex *page88(const OskMaterial *m) {
    if (!m->diffuse_key) return &maps[0].tex;
    unsigned flags=m->flags&(OSK_MAT_PALETTE_ALPHA|OSK_MAT_PALETTE_COLOR);
    unsigned row=flags?(unsigned)(fminf(1,fmaxf(0,m->emissive[0]))*255):0;
    for (unsigned i=0;i<nfx88;i++) {
        Fx88 *f=fx88+i;
        if (f->diffuse!=m->diffuse_key || f->flags!=flags ||
            (flags && (f->palette!=m->env_mask_key || f->row!=row))) continue;
        if (!f->tex.data) {
            if (!C3D_TexInit(&f->tex,f->w,f->h,GPU_RGBA4)) break;
            if (fseek(file88,f->offset,SEEK_SET) || fread(f->tex.data,2,f->w*f->h,file88)!=f->w*f->h) {
                C3D_TexDelete(&f->tex);
                f->tex=(C3D_Tex){0};
                break;
            }
            C3D_TexSetFilter(&f->tex,GPU_LINEAR,GPU_LINEAR);
            C3D_TexSetWrap(&f->tex,m->clamp_mode&1?GPU_CLAMP_TO_EDGE:GPU_REPEAT,
                          m->clamp_mode&2?GPU_CLAMP_TO_EDGE:GPU_REPEAT);
            C3D_TexFlush(&f->tex);
        }
        return &f->tex;
    }
    missing88++;
    return NULL;
}
static void blend88(const OskMaterial *m) {
    bool add=(m->flags&OSK_MAT_ALPHA_BLEND) && m->blend_dst==0;
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,add && m->blend_src==0?GPU_ONE:GPU_SRC_ALPHA,
                   add?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
}
static void tint88(const OskMaterial *m,const u8 *color,float *out) {
    for (int k=0;k<3;k++) {
        float c=m->flags&OSK_MAT_VERTEX_COLOR?color[k]/255.f:1.f;
        if (m->flags&OSK_MAT_PALETTE_COLOR) c=1;
        else if (m->flags&OSK_MAT_EFFECT) c*=m->emissive[k];
        out[k]=fminf(1,c*(m->emissive[3]>0?m->emissive[3]:1));
    }
    out[3]=m->alpha*(m->flags&OSK_MAT_VERTEX_ALPHA?color[3]/255.f:1.f);
}
// Same 32-byte instance layout as engine/fx/particles.c.
typedef struct { float pos[3],half; u8 col[4]; s16 rot[2]; u16 uv[4]; } Sprite88;
static void particles88(const OskDrawItem *d,const OskMaterial *mat,C3D_Tex *tex) {
    const Sprite88 *p=d->particles->inst;
    unsigned first=vertices84;
    for (unsigned j=0;j<d->particles->count && vertices84+6<=MAX84*6;j++,p++) {
        float c=p->rot[0]/32767.f,s=p->rot[1]/32767.f;
        const int corner[]={0,1,3,3,1,2};
        for (int k=0;k<6;k++) {
            int r=corner[k],u=r==1 || r==2,v=r>=2;
            float x=(u?1:-1)*p->half,z=(v?-1:1)*p->half;
            RwVertex *o=stream84->v+vertices84;
            o->xyz[0]=p->pos[0]-x*c+z*s;
            o->xyz[1]=p->pos[1];
            o->xyz[2]=p->pos[2]+x*s+z*c;
            tint88(mat,p->col,o->rgba);
            stream84->uv[vertices84][0]=p->uv[u*2]/65535.f;
            stream84->uv[vertices84][1]=1-p->uv[v*2+1]/65535.f;
            vertices84++;
        }
        sprites88++;
    }
    if (vertices84>first) {
        blend88(mat);
        C3D_TexBind(0,tex);
        C3D_DrawArrays(GPU_TRIANGLES,first,vertices84-first);
    }
}
static void render88(void) {
    unsigned first=vertices84,ni=0;
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    // Work in the Vita magic camera's world coordinates until all submeshes
    // and particles have been emitted. Never fit a moving cloud to its AABB.
    for (unsigned i=0;i<objects86->count;i++) {
        const OskDrawItem *d=objects86->items+i;
        if (!d->mesh || (!d->world && !d->particles)) continue;
        const u8 *base=(const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h=(const void *)base;
        if (h->magic!=OSK_MESH_MAGIC || d->submesh>=h->submesh_count) continue;
        const OskSubmesh *sub=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
        if (sub->material>=h->material_count) continue;
        const OskMaterial *m=(const OskMaterial *)(base+h->material_offset)+sub->material;
        C3D_Tex *tex=page88(m);
        if (!tex) continue;
        mapped86+=m->diffuse_key!=0;
        if (d->particles) { particles88(d,m,tex); continue; }
        if (h->vertex_stride<20 || !sub->index_count || sub->vertex_count>MAX84*6-vertices84 ||
            sub->index_count>65536-ni) continue;
        const u16 *idx=(const u16 *)(base+h->index_offset)+sub->index_first;
        unsigned start=ni;
        for (unsigned j=0;j<sub->index_count;j++) stream84->idx[ni++]=vertices84+idx[j];
        const u8 *src=base+h->vertex_offset+sub->vertex_first*h->vertex_stride;
        for (unsigned j=0;j<sub->vertex_count;j++,src+=h->vertex_stride) {
            RwVertex *o=stream84->v+vertices84;
            float pos[3];
            for (int k=0;k<3;k++) pos[k]=((const s16*)src)[k]*h->pos_scale[k]+h->pos_bias[k];
            for (int k=0;k<3;k++) {
                const float *r=d->world+4*k;
                o->xyz[k]=r[0]*pos[0]+r[1]*pos[1]+r[2]*pos[2]+r[3];
            }
            tint88(m,src+16,o->rgba);
            for (int k=0;k<2;k++)
                stream84->uv[vertices84][k]=model_uv(((const u16*)src)[6+k])*m->uv_scale[k]+m->uv_offset[k];
            stream84->uv[vertices84][1]=1-stream84->uv[vertices84][1];
            vertices84++;
        }
        blend88(m);
        C3D_TexBind(0,tex);
        C3D_DrawElements(GPU_TRIANGLES,sub->index_count,C3D_UNSIGNED_SHORT,stream84->idx+start);
    }
    for (unsigned j=first;j<vertices84;j++) {
        float *p=stream84->v[j].xyz;
        float x=p[0]-22,z=p[2]-6,fit=1500/fmaxf(100,-p[1]);
        p[0]=z*fit/120; p[1]=-.535f+x*fit/200; p[2]=-.5f;
    }
    if (ni) GSPGPU_FlushDataCache(stream84->idx,ni*2);
    triangles86=ni/3;
    start84=vertices84;
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
}
