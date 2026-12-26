/* Experimental RGB ramp lookup on texture unit 1. One immutable 64x8
 * texture per palette/gain pair. Sampling outside the 33 stops clamps
 * to the endpoint. Keep the CPU path for lighting and nonlinear alpha. */
extern u8 _binary_palette96_shbin_start[],_binary_palette96_shbin_end[];
static bool walk_unlocked96,maestro96;
static struct {
    DVLB_s *binary;
    shaderProgram_s shader;
    bool initialized,ready;
    unsigned count,vertices,draws;
    struct { u64 key; float gain; C3D_Tex tex; } ramps[8];
} ma96;

static void maestro_init96(void) {
    if (!maestro96) return;
    ma96.binary=DVLB_ParseFile((u32*)_binary_palette96_shbin_start,
                              _binary_palette96_shbin_end-_binary_palette96_shbin_start);
    if (!ma96.binary || R_FAILED(shaderProgramInit(&ma96.shader))) return;
    ma96.initialized=true;
    if (R_FAILED(shaderProgramSetVsh(&ma96.shader,&ma96.binary->DVLE[0]))) return;
    ma96.ready=shaderInstanceGetUniformLocation(ma96.shader.vertexShader,"projection")==screen.matrix &&
               shaderInstanceGetUniformLocation(ma96.shader.vertexShader,"palette")==screen.color_scale;
}
static void maestro_close96(void) {
    for (unsigned i=0;i<ma96.count;i++) C3D_TexDelete(&ma96.ramps[i].tex);
    if (ma96.initialized) shaderProgramFree(&ma96.shader);
    if (ma96.binary) DVLB_Free(ma96.binary);
    memset(&ma96,0,sizeof ma96);
}
static C3D_Tex *maestro_ramp96(const DynFxMat *q) {
    u64 key=q->m->env_mask_key;
    for (unsigned i=0;i<ma96.count;i++)
        if (ma96.ramps[i].key==key && ma96.ramps[i].gain==q->emult) return &ma96.ramps[i].tex;
    if (ma96.count>=8) return NULL;
    C3D_Tex *tex=&ma96.ramps[ma96.count].tex;
    if (!C3D_TexInit(tex,64,8,GPU_RGBA8)) return NULL;
    ma96.ramps[ma96.count].key=key;
    ma96.ramps[ma96.count++].gain=q->emult;
    static const unsigned spread[]={0,1,4,5,16,17,20,21};
    for (unsigned x=0;x<64;x++) {
        u32 color=0;
        for (unsigned k=0;k<3;k++) {
            float t=q->pal->col[x>32?32:x][k]*q->emult;
            color=(color<<8)|(u32)(t>=1.f?255.f:t>0.f?t*255.f+.5f:0.f);
        }
        for (unsigned y=0;y<8;y++)
            ((u32*)tex->data)[64*(x>>3)+spread[x&7]+2*spread[y]]=(color<<8)|255;
    }
    C3D_TexSetFilter(tex,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(tex,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
    C3D_TexFlush(tex);
    return tex;
}
static void maestro_begin96(C3D_Tex *tex,const DynFxMat *q,const u8 tint[4]) {
    float r=tint[3]?tint[0]/255.f:1.f, a=tint[3]?tint[3]/255.f:1.f;
    C3D_BindProgram(&ma96.shader);
    C3D_FVUnifSet(GPU_VERTEX_SHADER,screen.color_scale,.5f*q->s.emissive[0]*r,.5f,.5f/64.f,q->s.alpha*a);
    C3D_TexBind(1,tex);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvSrc(env,C3D_RGB,GPU_TEXTURE1,GPU_TEXTURE0,0);
    C3D_DirtyTexEnv(env);
}
static void maestro_end96(void) {
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvSrc(env,C3D_RGB,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_DirtyTexEnv(env);
    /* Citro3D checks tex->type for units > 0. Keep the immutable ramp
     * bound; no normal TEV stage references unit 1. */
    C3D_BindProgram(&screen.shader);
    C3D_FVUnifSet(GPU_VERTEX_SHADER,screen.color_scale,1,1,1,1);
}
