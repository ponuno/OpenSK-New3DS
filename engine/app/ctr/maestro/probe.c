/* Standalone PICA200 TEX3 readback. No engine state or game data. */
#include <3ds.h>
#include <citro3d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

extern u8 _binary_probe_shbin_start[], _binary_probe_shbin_end[];
enum { W=128, H=64, SIZE=W*H*4 };
static C3D_ProcTex pt;
static C3D_ProcTexLut identity, square, smooth;
static C3D_ProcTexColorLut colors;
static C3D_RenderTarget *target;
static u32 *pixels;

static void tables(void)
{
    float data[129];
    for (int i=0;i<=128;i++) data[i]=i/128.f;
    ProcTexLut_FromArray(&identity,data);
    for (int i=0;i<=128;i++) data[i]*=data[i];
    ProcTexLut_FromArray(&square,data);
    for (int i=0;i<=128;i++) data[i]*=3-2*i/128.f;
    ProcTexLut_FromArray(&smooth,data);
    /* ABGR. Nonzero offset tests more than one 33-stop ramp per table. */
    u32 ramp[33];
    for (int i=0;i<=32;i++) ramp[i]=0xff400000u | ((255-7*i)<<8) | (7*i);
    ProcTexColorLut_Write(&colors,ramp,33,33);
}

enum Mode { LINE, RADIAL, NOISE, RESET, ALPHA };
static bool draw(enum Mode mode)
{
    if (!C3D_FrameBegin(C3D_FRAME_SYNCDRAW)) return false;
    C3D_RenderTargetClear(target,C3D_CLEAR_COLOR,0,0);
    C3D_FrameDrawOn(target);
    C3D_ProcTexInit(&pt,33,33);
    C3D_ProcTexClamp(&pt,GPU_PT_CLAMP_TO_EDGE,GPU_PT_CLAMP_TO_EDGE);
    C3D_ProcTexCombiner(&pt,true,mode==RADIAL?GPU_PT_SQRT2:GPU_PT_U,GPU_PT_V);
    C3D_ProcTexFilter(&pt,GPU_PT_LINEAR);
    if (mode==NOISE) {
        C3D_ProcTexNoiseCoefs(&pt,C3D_ProcTex_U,.25f,8.f,.125f);
        C3D_ProcTexLutBind(GPU_LUT_NOISE,&smooth);
    }
    C3D_ProcTexBind(1,mode==RESET?NULL:&pt);
    C3D_ProcTexLutBind(GPU_LUT_RGBMAP,&identity);
    C3D_ProcTexLutBind(GPU_LUT_ALPHAMAP,&square);
    C3D_ProcTexColorLutBind(&colors);
    C3D_TexEnv *tev=C3D_GetTexEnv(0);
    C3D_TexEnvInit(tev);
    C3D_TexEnvSrc(tev,C3D_Both,mode==RESET?GPU_CONSTANT:GPU_TEXTURE3,0,0);
    C3D_TexEnvColor(tev,0xff332211);
    C3D_DirtyTexEnv(tev);
    C3D_ImmDrawBegin(GPU_TRIANGLE_STRIP);
    for (int i=0;i<4;i++) {
        C3D_ImmSendAttrib(i&1?1:-1,i&2?1:-1,-.5f,1);
        C3D_ImmSendAttrib(i&1?1:0,mode==ALPHA?(i&1?0:1):.375f,0,0);
    }
    C3D_ImmDrawEnd();
    C3D_FrameEnd(0);
    C3D_SyncDisplayTransfer(target->frameBuf.colorBuf,GX_BUFFER_DIM(W,H),
                            pixels,GX_BUFFER_DIM(W,H),
                            GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                            GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
    GSPGPU_InvalidateDataCache(pixels,SIZE);
    return true;
}

static int run(FILE *log)
{
    const enum Mode cases[]={LINE,RADIAL,ALPHA,NOISE,NOISE,RESET,LINE};
    u32 line[W],noise[W];
    bool have_noise=false;
    int failures=0;
    for (unsigned j=0;j<sizeof cases/sizeof *cases;j++) {
        enum Mode m=cases[j];
        if (!aptMainLoop() || !draw(m)) return 1;
        const u32 *row=pixels+W*(H/2);
        int peak=0,changed=0;
        for (int x=0;x<W;x++) {
            float u=(x+.5f)/W;
            float t=m==RADIAL?fminf(1,sqrtf(u*u+.375f*.375f)):u;
            int r=lroundf(224*t);
            int ref[]={r,255-r,64,m==ALPHA?(int)lroundf(255*(1-u)*(1-u)):36};
            if (m==RESET) {
                if (row[x]!=0x112233ff) failures++;
            } else if (m==NOISE) {
                if (abs((int)(row[x]>>24)-(int)(line[x]>>24))>3) changed++;
                int red=row[x]>>24, green=(row[x]>>16)&255;
                if (abs(red+green-255)>3 || ((row[x]>>8)&255)!=64 ||
                    abs((int)(row[x]&255)-36)>3) failures++;
                if (!have_noise) noise[x]=row[x];
                else if (noise[x]!=row[x]) failures++;
            } else {
                for (int k=0;k<4;k++) {
                    int err=abs((int)((row[x]>>(24-8*k))&255)-ref[k]);
                    if (err>peak) peak=err;
                }
                if (!j) line[x]=row[x];
                else if (m==LINE && line[x]!=row[x]) failures++;
            }
        }
        if (m==NOISE) have_noise=true;
        if (peak>3 || (m==NOISE && changed<W/4)) failures++;
        fprintf(log,"case %u mode %d first %08lx mid %08lx last %08lx peak %d changed %d failures %d\n",
                j,m,row[0],row[W/2],row[W-1],peak,changed,failures);
        fflush(log);
    }
    return failures;
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    FILE *log=fopen("sdmc:/OpenSK-maestro.txt","w");
    if (!log || !C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return 1;
    DVLB_s *bin=DVLB_ParseFile((u32*)_binary_probe_shbin_start,
                              _binary_probe_shbin_end-_binary_probe_shbin_start);
    shaderProgram_s shader;
    target=C3D_RenderTargetCreate(W,H,GPU_RB_RGBA8,-1);
    pixels=linearAlloc(SIZE);
    if (!bin || !target || !pixels || R_FAILED(shaderProgramInit(&shader)) ||
        R_FAILED(shaderProgramSetVsh(&shader,&bin->DVLE[0]))) return 1;
    GSPGPU_FlushDataCache(pixels,SIZE);
    C3D_BindProgram(&shader);
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,4);
    AttrInfo_AddLoader(attrs,1,GPU_FLOAT,4);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    tables();
    int failed=run(log);
    fprintf(log,"%s\n",failed?"FAIL":"PASS");
    fclose(log);
    printf("TEX3 %s\nsdmc:/OpenSK-maestro.txt\nSTART: exit\n",failed?"FAIL":"PASS");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown()&KEY_START) break;
        gspWaitForVBlank();
    }
    linearFree(pixels);
    C3D_RenderTargetDelete(target);
    shaderProgramFree(&shader);
    DVLB_Free(bin);
    C3D_Fini();
    gfxExit();
    return failed!=0;
}
