/* Does the PICA geometry emitter retain its shared edge? Compare every
 * pixel to a full-emission control with the same draw boundaries. */
#include <3ds.h>
#include <citro3d.h>
#include <stdio.h>
#include <string.h>

extern u8 _binary_primitive_shbin_start[], _binary_primitive_shbin_end[];
enum { N=64, COUNT=N*N, BYTES=4*COUNT };
typedef struct {
    float vertices[5][4];
    u16 full[8],reuse[8],negative[8];
} Mesh;
static const Mesh mesh={
    {{-1,-1,-.5f,1},{1,1,-.5f,1},{-1,1,-.5f,1},{1,-1,-.5f,1},{1,-1,.5f,1}},
    /* Re-emitting the dummy edge collapses triangle two. */
    {0,1,2,0,1,3}, {0,1,2,0,0,4}, {0,1,2,0,0,3}
};
static u32 reference[COUNT];

static int measure(FILE *log,C3D_RenderTarget *rt,Mesh *buf,u32 *pixels)
{
    const char *names[]={"single","split","split_reset"};
    int different=0;
    for (int mode=0;mode<3;mode++) for (int test=0;test<3;test++) {
        const u16 *idx=test==2?buf->negative:test?buf->reuse:buf->full;
        if (!aptMainLoop() || !C3D_FrameBegin(C3D_FRAME_SYNCDRAW)) return -1;
        C3D_RenderTargetClear(rt,C3D_CLEAR_COLOR,0,0);
        C3D_FrameDrawOn(rt);
        C3D_BoolUnifSet(GPU_GEOMETRY_SHADER,0x68+15,false);
        C3D_DrawElements(GPU_GEOMETRY_PRIM,mode?3:6,C3D_UNSIGNED_SHORT,idx);
        if (mode) {
            if (mode==2) C3D_BoolUnifSet(GPU_GEOMETRY_SHADER,0x68+15,false);
            C3D_DrawElements(GPU_GEOMETRY_PRIM,3,C3D_UNSIGNED_SHORT,idx+3);
        }
        C3D_FrameEnd(0);
        C3D_SyncDisplayTransfer(rt->frameBuf.colorBuf,GX_BUFFER_DIM(N,N),pixels,
            GX_BUFFER_DIM(N,N),GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
            GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
        GSPGPU_InvalidateDataCache(pixels,BYTES);
        int red=0,green=0,covered=0,delta=0;
        for (int i=0;i<COUNT;i++) {
            u32 p=pixels[i];
            covered+=(p&255)==255;
            red+=(p>>24)>128;
            green+=((p>>16)&255)>128;
            if (test) delta+=p!=reference[i];
            else reference[i]=p;
        }
        fprintf(log,"%s %s covered=%d red=%d green=%d diff=%d\n",
                names[mode],test==2?"negative":test?"reuse":"full",covered,red,green,delta);
        fflush(log);
        if (!test && (covered!=COUNT || red<400 || red+green<800)) return -1;
        if (test==2 && (delta<1900 || delta>2200 || covered+delta!=COUNT)) return -1;
        if (test==1 && delta) different++;
    }
    return different;
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    FILE *log=fopen("sdmc:/OpenSK-primitive.txt","w");
    if (!log || !C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return 1;
    DVLB_s *bin=DVLB_ParseFile((u32*)_binary_primitive_shbin_start,
        _binary_primitive_shbin_end-_binary_primitive_shbin_start);
    shaderProgram_s shader;
    C3D_RenderTarget *rt=C3D_RenderTargetCreate(N,N,GPU_RB_RGBA8,-1);
    Mesh *buf=linearAlloc(sizeof mesh);
    u32 *pixels=linearAlloc(BYTES);
    if (!bin || bin->numDVLE!=2 || !rt || !buf || !pixels ||
        R_FAILED(shaderProgramInit(&shader)) ||
        R_FAILED(shaderProgramSetVsh(&shader,&bin->DVLE[0])) ||
        R_FAILED(shaderProgramSetGsh(&shader,&bin->DVLE[1],1))) return 1;
    memcpy(buf,&mesh,sizeof mesh);
    GSPGPU_FlushDataCache(buf,sizeof mesh);
    GSPGPU_FlushDataCache(pixels,BYTES);
    C3D_BindProgram(&shader);
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,4);
    C3D_BufInfo *info=C3D_GetBufInfo();
    BufInfo_Init(info);
    BufInfo_Add(info,buf->vertices,16,1,0);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
    int result=measure(log,rt,buf,pixels);
    const char *status=result<0?"INVALID":result?"DIFFERENT":"MATCH";
    fprintf(log,"%s\n",status);
    fclose(log);
    printf("Fixed primitive: %s\nsdmc:/OpenSK-primitive.txt\nSTART: exit\n",status);
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown()&KEY_START) break;
        gspWaitForVBlank();
    }
    C3D_Fini();
    linearFree(buf);
    linearFree(pixels);
    shaderProgramFree(&shader);
    DVLB_Free(bin);
    gfxExit();
    return result<0;
}
