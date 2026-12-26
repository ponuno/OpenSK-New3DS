extern u8 _binary_refine_shbin_start[],_binary_refine_shbin_end[];
static struct { u32 batch,count; float *weights; u16 *indices; } pe[DLG_COUNT];
static int pe_mask,pe_select,pe_mode,pe_faces,pe_pause;
static bool pe_ready;

static bool read_patches(FILE *f) {
    char magic[4];
    if (fread(magic,4,1,f)!=1 || memcmp(magic,"P32B",4)) return false;
    for (int i=0;i<DLG_COUNT;++i) {
        const NpcView *v=npc_views+i;
        u32 h[5];
        if (fread(h,sizeof(h),1,f)!=1 || h[0]>=v->desc->batch_count) return false;
        const NpcBatch *b=v->batches+h[0];
        if (!b->icount || b->icount%3 || b->icount>6000 || h[1]!=b->vcount || h[2]!=b->icount) return false;
        if (!h[3] || h[3]>b->icount/3) return false;
        const u8 *src=(const u8*)(v->indices+b->istart);
        u32 crc=~0u;
        for (u32 j=0;j<2*b->icount;++j) {
            crc^=src[j];
            for (int k=0;k<8;++k) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
        }
        if (~crc!=h[4]) return false;
        pe[i].count=h[3];
        size_t bytes=b->vcount*8+h[3]*68+(b->icount-3*h[3])*2;
        pe[i].batch=h[0];
        pe[i].weights=linearAlloc(bytes);
        if (!pe[i].weights || fread(pe[i].weights,bytes,1,f)!=1) return false;
        pe[i].indices=(u16*)(pe[i].weights+2*b->vcount);
        for (u32 j=0;j<h[3];++j) {
            const u16 *p=pe[i].indices+34*j;
            if (*p!=33) return false;
            for (int k=1;k<=33;++k) if (p[k]>=b->vcount) return false;
        }
        for (u32 j=0;j<b->icount-3*h[3];++j)
            if (pe[i].indices[h[3]*34+j]>=b->vcount) return false;
        GSPGPU_FlushDataCache(pe[i].weights,bytes);
    }
    return true;
}
static bool load_patches(void) {
    if (!npc_map_count) return false;
    FILE *f=fopen("sdmc:/3ds/Riverwood31/faces32.bin","rb");
    if (!f) return false;
    bool ok=read_patches(f);
    fclose(f);
    if (!ok || !init_program(&refine,_binary_refine_shbin_start,_binary_refine_shbin_end) ||
        R_FAILED(shaderProgramSetGsh(&refine.program,&refine.shader->DVLE[1],0))) return false;
    pe_mask=shaderInstanceGetUniformLocation(refine.program.geometryShader,"mask");
    pe_select=shaderInstanceGetUniformLocation(refine.program.vertexShader,"mode");
    return pe_mask>=0 && pe_select>=0;
}
static void draw_patch(int i,const RwVertex *verts,const float *uv,const NpcBatch *b,const C3D_Mtx *matrix) {
    bind_program(&refine,matrix);
    bool loop=pe_mode==2;
    C3D_FVUnifSet(GPU_VERTEX_SHADER,pe_select,!loop,loop,0,0);
    C3D_FVUnifSet(GPU_GEOMETRY_SHADER,pe_mask,loop?.375f:5.f/12,loop?.125f:1.f/12,loop,0);
    buffers(verts,uv);
    BufInfo_Add(C3D_GetBufInfo(),pe[i].weights,8,1,3);
    C3D_TexBind(0,npc_maps+b->texture);
    C3D_AlphaTest(false,GPU_GEQUAL,0);
    pe_faces=pe[i].count;
    C3D_DrawElements(GPU_GEOMETRY_PRIM,pe_faces*34,C3D_UNSIGNED_SHORT,pe[i].indices);
    ++calls; triangles+=pe_faces*(loop?4:6);
    bind_program(&surface,matrix);
    int rest=b->icount-3*pe_faces;
    if (rest) {
        buffers(verts,uv);
        C3D_DrawElements(GPU_TRIANGLES,rest,C3D_UNSIGNED_SHORT,pe[i].indices+34*pe_faces);
        ++calls; triangles+=rest/3;
    }
}
