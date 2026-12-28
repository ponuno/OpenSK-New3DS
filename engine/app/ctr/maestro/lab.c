/* PICA200 Primitive Engine laboratory. No game assets or system changes. */
#include <3ds.h>
#include <citro3d.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define ROOT "sdmc:/OpenSK-Lab"
#define BINARY(name) extern u8 _binary_##name##_shbin_start[],_binary_##name##_shbin_end[]
#define PROGRAM(name, stride) {#name,_binary_##name##_shbin_start,_binary_##name##_shbin_end,stride}
BINARY(fixed);
BINARY(point);
BINARY(variable);
enum { FIXED, POINT, VARIABLE, PROGRAMS };
enum { SINGLE, SPLIT, RESET, LIST, FRAME, PRESET, FRONT, BACK, INV_FRONT, INV_BACK, CASES };
enum { FULL, NEGATIVE, REUSE, VARIANTS };
enum { CONTROLS, MATRIX, BENCH, ALL };
enum { N=64, PIXELS=N*N, BYTES=4*PIXELS, PAIRS=128, WARM=5, SAMPLES=30 };
static const char *cases[]={"single","split","reset","list","frame","preset","front","back","inv_front","inv_back"};
static const char *variants[]={"full","negative","reuse"};
static const char *profiles[]={"controls","matrix","bench","all"};
static const struct { const char *name; u8 *start,*end; int stride; } binaries[]={
    PROGRAM(fixed,1),PROGRAM(point,3),PROGRAM(variable,1)
};
static DVLB_s *bin[PROGRAMS];
static shaderProgram_s program[PROGRAMS];
static C3D_RenderTarget *rt;
static u32 *pixels,ref[PIXELS];
static float (*vertices)[4];
static u8 *indices;
static FILE *journal,*raw;
static char folder[80];
static int sequence,invalid,different;
static bool stopped;

static bool running(void)
{
    if (!aptMainLoop()) return false;
    hidScanInput();
    if (hidKeysDown()&KEY_START) stopped=true;
    return !stopped;
}

static bool init_gpu(void)
{
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
    rt=C3D_RenderTargetCreate(N,N,GPU_RB_RGBA8,-1);
    pixels=linearAlloc(BYTES);
    indices=linearAlloc(16*PAIRS);
    static const float pos[][4]={
        {-1,-1,-.5f,1},{1,1,-.5f,1},{-1,1,-.5f,1},{1,-1,-.5f,1},{1,-1,.5f,1}
    };
    vertices=linearAlloc(sizeof pos);
    if (!rt || !pixels || !indices || !vertices) return false;
    memcpy(vertices,pos,sizeof pos);
    GSPGPU_FlushDataCache(vertices,sizeof pos);
    GSPGPU_FlushDataCache(pixels,BYTES);
    for (int p=0;p<PROGRAMS;p++) {
        bin[p]=DVLB_ParseFile((u32*)binaries[p].start,binaries[p].end-binaries[p].start);
        if (!bin[p] || bin[p]->numDVLE!=2 || R_FAILED(shaderProgramInit(&program[p])) ||
            R_FAILED(shaderProgramSetVsh(&program[p],&bin[p]->DVLE[0])) ||
            R_FAILED(shaderProgramSetGsh(&program[p],&bin[p]->DVLE[1],binaries[p].stride))) return false;
    }
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,4);
    C3D_BufInfo *info=C3D_GetBufInfo();
    BufInfo_Init(info);
    if (BufInfo_Add(info,vertices,16,1,0)<0) return false;
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
    return true;
}

static void close_gpu(void)
{
    C3D_Fini();
    for (int p=0;p<PROGRAMS;p++) {
        shaderProgramFree(&program[p]);
        DVLB_Free(bin[p]);
    }
    linearFree(vertices);
    linearFree(indices);
    linearFree(pixels);
}

/* Variable primitives have two main vertices plus one position and a
 * count prefix. Reuse must work even with a collapsed second input edge. */
static int prepare(int p,int width,int v,int pairs)
{
    const u8 pair[]={3,0,1,2,3,0,v==FULL?1:0,v==REUSE?4:3};
    int n=0;
    for (int j=0;j<pairs;j++) for (int i=0;i<8;i++) {
        if (p!=VARIABLE && i%4==0) continue;
        if (width==1) indices[n]=pair[i];
        else ((u16*)indices)[n]=pair[i];
        n++;
    }
    GSPGPU_FlushDataCache(indices,n*width);
    return n;
}

static bool submit(int p,int width,int c,int count)
{
    int type=width==1?C3D_UNSIGNED_BYTE:C3D_UNSIGNED_SHORT;
    bool split=c>=SPLIT && c<=FRAME;
    if (!C3D_FrameBegin(0)) return false;
    C3D_RenderTargetClear(rt,C3D_CLEAR_COLOR,0,0);
    C3D_FrameDrawOn(rt);
    C3D_BindProgram(&program[p]);
    C3D_CullFace(c<FRONT?GPU_CULL_NONE:(c==FRONT || c==INV_FRONT)?GPU_CULL_FRONT_CCW:GPU_CULL_BACK_CCW);
    /* Citro3D takes a uniform location, not the register number. */
    C3D_BoolUnifSet(GPU_GEOMETRY_SHADER,0x68,c>=INV_FRONT);
    C3D_BoolUnifSet(GPU_GEOMETRY_SHADER,0x68+15,c==PRESET);
    C3D_DrawElements(GPU_GEOMETRY_PRIM,split?count/2:count,type,indices);
    if (split) {
        if (c==RESET) C3D_BoolUnifSet(GPU_GEOMETRY_SHADER,0x68+15,false);
        if (c==LIST) C3D_FrameSplit(0);
        if (c==FRAME) {
            C3D_FrameEnd(0);
            if (!C3D_FrameBegin(0)) return false;
            C3D_FrameDrawOn(rt);
        }
        C3D_DrawElements(GPU_GEOMETRY_PRIM,count/2,type,indices+width*(count/2));
    }
    C3D_FrameEnd(0);
    return true;
}

static bool sync_log(void)
{
    return fflush(journal)==0 && !ferror(journal);
}

static bool capture(int p,int width,int c,int v,int rep)
{
    fprintf(journal,"begin,%d,%s,%d,%s,%s,%d\n",sequence,binaries[p].name,
            width*8,cases[c],variants[v],rep);
    if (!sync_log()) return false;
    int count=prepare(p,width,v,1);
    if (!submit(p,width,c,count)) return false;
    C3D_SyncDisplayTransfer(rt->frameBuf.colorBuf,GX_BUFFER_DIM(N,N),pixels,
        GX_BUFFER_DIM(N,N),GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
        GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
    GSPGPU_InvalidateDataCache(pixels,BYTES);
    int red=0,green=0,covered=0,delta=0;
    u32 checksum=2166136261u;
    for (int i=0;i<PIXELS;i++) {
        u32 value=pixels[i];
        checksum=(checksum^value)*16777619u;
        covered+=(value&255)==255;
        red+=(value>>24)>128;
        green+=((value>>16)&255)>128;
        if (v==FULL) ref[i]=value;
        else delta+=value!=ref[i];
    }
    if (v==FULL && (c<FRONT?(covered!=PIXELS || red+green<800):
                    (covered<1900 || covered>2200))) invalid++;
    if (v==NEGATIVE && c<FRONT && (delta<1900 || delta>2200 || covered+delta!=PIXELS)) invalid++;
    if (v==REUSE && delta) different++;
    if (fwrite(pixels,BYTES,1,raw)!=1 || fflush(raw)) return false;
    fprintf(journal,"image,%d,%d,%d,%d,%d,%08lx\n",sequence++,covered,red,green,delta,checksum);
    return sync_log();
}

static bool benchmark(int p,int width,int v,int pairs)
{
    fprintf(journal,"batch,%s,%d,%s,%d,%d,%d\n",binaries[p].name,width*8,variants[v],pairs,WARM,SAMPLES);
    if (!sync_log()) return false;
    int n=prepare(p,width,v,pairs);
    float cpu[SAMPLES],gpu[SAMPLES],usage[SAMPLES];
    for (int i=-WARM;i<SAMPLES;i++) {
        if (!running() || !submit(p,width,SINGLE,n)) return false;
        /* Begin waits for queue completion. Close the empty frame before
         * the next sample. No readback, file IO or vblank in the sample. */
        if (!C3D_FrameBegin(0)) return false;
        if (i>=0) {
            cpu[i]=C3D_GetProcessingTime();
            gpu[i]=C3D_GetDrawingTime();
            usage[i]=C3D_GetCmdBufUsage();
        }
        C3D_FrameEnd(0);
    }
    for (int i=0;i<SAMPLES;i++)
        fprintf(journal,"time,%d,%.6f,%.6f,%.6f\n",i,cpu[i],gpu[i],usage[i]);
    return sync_log();
}

static bool run(int profile,int selected,int repeats)
{
    for (int p=0;p<PROGRAMS;p++) {
        if (selected!=PROGRAMS && selected!=p) continue;
        for (int width=1;width<=2;width++) {
            printf("%s %d-bit\n",binaries[p].name,width*8);
            int limit=profile==BENCH?1:CASES;
            for (int rep=0;rep<repeats;rep++) for (int c=0;c<limit;c++) {
                for (int v=0;v<(profile==CONTROLS?2:VARIANTS);v++) {
                    if (!running() || !capture(p,width,c,v,rep)) return false;
                    if (invalid) return false;
                }
            }
            if (profile>=BENCH) {
                if (different) return false;
                for (int pairs=1;pairs<=PAIRS;pairs*=2) {
                    if (!benchmark(p,width,FULL,pairs) || !benchmark(p,width,REUSE,pairs)) return false;
                }
            }
        }
    }
    return true;
}

static bool open_run(int profile,int selected,int repeats,bool automatic)
{
    if (mkdir(ROOT,0777) && errno!=EEXIST) return false;
    for (unsigned i=1;;i++) {
        snprintf(folder,sizeof folder,ROOT "/run-%05u",i);
        if (!mkdir(folder,0777)) break;
        if (errno!=EEXIST || i>=99999) return false;
    }
    char path[128];
    snprintf(path,sizeof path,"%s/events.csv",folder);
    journal=fopen(path,"w");
    snprintf(path,sizeof path,"%s/frames.bin",folder);
    raw=fopen(path,"wb");
    if (!journal || !raw) return false;
    u8 model=255;
    if (R_SUCCEEDED(cfguInit())) {
        CFGU_GetSystemModel(&model);
        cfguExit();
    }
    fprintf(journal,"lab,1,%s,%s,%s,%d,%u,%llu,%d\n",LAB_ID,profiles[profile],
            selected==PROGRAMS?"all":binaries[selected].name,repeats,model,osGetTime(),automatic);
    return sync_log();
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    int profile=CONTROLS,selected=PROGRAMS,repeats=1;
    FILE *request=fopen(ROOT "/once.txt","r");
    bool automatic=request!=NULL;
    if (request) {
        int ok=fscanf(request,"%d%d%d",&profile,&selected,&repeats);
        fclose(request);
        if (remove(ROOT "/once.txt") || ok!=3 || profile<0 || profile>ALL ||
            selected<0 || selected>PROGRAMS || repeats<1 || repeats>10) return 1;
    } else {
        bool confirmed=false;
        while (running()) {
            u32 k=hidKeysDown();
            if (k&KEY_RIGHT) profile=(profile+1)%4;
            if (k&KEY_LEFT) profile=(profile+3)%4;
            if (k&KEY_UP) selected=(selected+1)%4;
            if (k&KEY_DOWN) selected=(selected+3)%4;
            if (k&KEY_X) repeats=repeats==1?3:repeats==3?10:1;
            printf("\x1b[HOpenSK Primitive Engine Lab\n%s\n\n"
                   "Left/Right: %-10s\nUp/Down:    %-10s\nX: image repeats %d  \n\n"
                   "Controls: full + negative only\nMatrix:   add edge reuse\nBench:    single + timing sweep\n"
                   "All:      matrix + timing sweep\n\n"
                   "Reuse is experimental. Save work.\nKeep SD inserted. START cancels.\n"
                   "A: controls  L+R+A: experimental\n",LAB_ID,profiles[profile],
                   selected==PROGRAMS?"all":binaries[selected].name,repeats);
            if ((k&KEY_A) && (!profile || (hidKeysHeld()&(KEY_L|KEY_R))==(KEY_L|KEY_R))) {
                confirmed=true;
                break;
            }
            gspWaitForVBlank();
        }
        if (!confirmed) { gfxExit(); return 0; }
    }
    printf("\x1b[2J\x1b[H");
    bool opened=open_run(profile,selected,repeats,automatic);
    bool ready=opened && init_gpu();
    printf("%s\n",folder);
    bool done=ready && run(profile,selected,repeats);
    if (ready) close_gpu();
    if (raw && fclose(raw)) done=false;
    const char *status=done?"complete":stopped?"cancelled":invalid?"invalid":different?"diverged":"error";
    if (journal) {
        fprintf(journal,"end,%s,%d,%d,%d\n",status,sequence,invalid,different);
        if (fclose(journal)) status="write error";
    }
    printf("%s: %d images\nInvalid %d  Differences %d\nSTART: exit\n",status,sequence,invalid,different);
    while (running()) gspWaitForVBlank();
    gfxExit();
    return !done;
}
