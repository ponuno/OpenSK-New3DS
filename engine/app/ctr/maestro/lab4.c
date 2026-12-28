/* Lab 4: same point stream, CPU index filtering vs GS rejection vs clipping. */
#include <3ds.h>
#include <citro3d.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define ROOT "sdmc:/OpenSK-Lab4"
#define BIN(n) extern u8 _binary_##n##_shbin_start[],_binary_##n##_shbin_end[]
BIN(clip4); BIN(reject4);
enum { PROBE, CHECK, CULL, LOD, ALL, PROFILES };
enum { CLIP, CPU, GS, N=128, MAX=1000, BYTES=N*N*4 };
static const char *profiles[]={"probe","check","cull","lod","all"};
static const char *paths[]={"clip","cpu","gs"};
typedef struct {
    float pos[MAX][4];
    u16 all[MAX],visible[MAX];
} Stream;
static Stream *stream;
static u32 *pixels,reference[N*N];
static C3D_RenderTarget *rt;
static DVLB_s *bin[2];
static shaderProgram_s program[2];
static FILE *logfile,*frames,*steps;
static char folder[80];
static int test,images,samples,variant,block,count,expected;
static float limit;
static bool stopped;

static bool running(void)
{
    hidScanInput();
    if (!aptMainLoop() || (hidKeysDown()&KEY_START)) stopped=true;
    return !stopped;
}

static bool mark(const char *action)
{
    printf("\x1b[9;1H%-25s\n",action);
    fflush(stdout);
    fprintf(steps,"%llu,%d,%s,%d,%s\n",osGetTime(),test,paths[variant],block,action);
    return !fflush(steps) && !ferror(steps) && !fflush(logfile) && !ferror(logfile);
}

static bool begin(const char *timeout)
{
    u64 start=svcGetSystemTick();
    bool late=false;
    while (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) {
        u64 ticks=svcGetSystemTick()-start;
        if (!late && ticks>3ULL*SYSCLOCK_ARM11) {
            late=true;
            mark(timeout);
            printf("GPU timeout. Waiting for idle.\nKeep SD inserted.\n");
            fflush(stdout);
        }
        if (ticks>SYSCLOCK_ARM11/50) svcSleepThread(1000000);
    }
    if (late) C3D_FrameEnd(0);
    return !late;
}

static bool init_gpu(void)
{
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
    rt=C3D_RenderTargetCreate(N,N,GPU_RB_RGBA8,GPU_RB_DEPTH24_STENCIL8);
    stream=linearAlloc(sizeof *stream);
    pixels=linearAlloc(BYTES);
    if (!rt || !stream || !pixels) return false;
    GSPGPU_FlushDataCache(pixels,BYTES);
    bin[0]=DVLB_ParseFile((u32*)_binary_clip4_shbin_start,_binary_clip4_shbin_end-_binary_clip4_shbin_start);
    bin[1]=DVLB_ParseFile((u32*)_binary_reject4_shbin_start,_binary_reject4_shbin_end-_binary_reject4_shbin_start);
    for (int i=0;i<2;i++) {
        if (!bin[i] || bin[i]->numDVLE!=2 || R_FAILED(shaderProgramInit(&program[i])) ||
            R_FAILED(shaderProgramSetVsh(&program[i],&bin[i]->DVLE[0])) ||
            R_FAILED(shaderProgramSetGsh(&program[i],&bin[i]->DVLE[1],1))) return false;
    }
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false,GPU_GREATER,GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
    C3D_DirtyTexEnv(env);
    return true;
}

static void prepare(int lod,int percent,bool probe)
{
    count=probe?32:MAX;
    limit=probe?percent/50.f-1:1;
    expected=0;
    for (int i=0;i<count;i++) {
        int level=lod?lod:(i%3==0?2:i%3==1?8:16);
        float *p=stream->pos[i];
        p[0]=(i%32)*4/64.f-1;
        p[1]=(i/32)*4/64.f-1;
        p[2]=level==2?-.25f:level==8?-.5f:-.75f;
        p[3]=1;
        if (!probe && (i*37)%MAX>=percent*10) p[0]+=4;
        if (p[0]<limit) expected+=level;
        stream->all[i]=i;
    }
    GSPGPU_FlushDataCache(stream,sizeof *stream);
}

static bool setup(void)
{
    C3D_BindProgram(&program[variant==GS]);
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    C3D_BufInfo *info=C3D_GetBufInfo();
    AttrInfo_Init(attrs);
    BufInfo_Init(info);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,4);
    if (BufInfo_Add(info,stream->pos,16,1,0)<0) return false;
    for (int i=0;i<15;i++)
        C3D_FVUnifSet(GPU_GEOMETRY_SHADER,i,(i%3)*2/64.f,(i/3)/64.f,0,0);
    // Test the left edge against a pixel-centred boundary.
    C3D_FVUnifSet(GPU_GEOMETRY_SHADER,15,limit-1/128.f,-.375f,-.625f,1);
    return true;
}

static bool draw(float *prep,u64 *started)
{
    if (!running() || !begin("timeout before draw")) return false;
    if (started) *started=svcGetSystemTick();
    int n=count;
    u16 *indices=stream->all;
    if (variant==CPU) {
        u64 start=svcGetSystemTick();
        indices=stream->visible;
        n=0;
        for (int i=0;i<count;i++)
            if (stream->pos[i][0]<limit) indices[n++]=i;
        // FrameEnd(0) flushes the linear heap for all three variants.
        if (prep) *prep=(svcGetSystemTick()-start)*(1000.f/SYSCLOCK_ARM11);
    }
    C3D_RenderTargetClear(rt,C3D_CLEAR_ALL,0,0);
    if (n) {
        C3D_FrameDrawOn(rt);
        C3D_DrawElements(GPU_GEOMETRY_PRIM,n,C3D_UNSIGNED_SHORT,indices);
    }
    C3D_FrameEnd(0);
    return true;
}

static bool capture(void)
{
    if (!mark("draw") || !draw(NULL,NULL) || !begin("timeout draw")) return false;
    C3D_SyncDisplayTransfer(rt->frameBuf.colorBuf,GX_BUFFER_DIM(N,N),pixels,
        GX_BUFFER_DIM(N,N),GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
        GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
    if (!mark("transfer")) { C3D_FrameEnd(0); return false; }
    C3D_FrameEnd(0);
    if (!begin("timeout transfer")) return false;
    C3D_FrameEnd(0);
    GSPGPU_InvalidateDataCache(pixels,BYTES);
    int area=0,delta=0;
    u32 hash=2166136261u;
    for (int i=0;i<N*N;i++) {
        if (variant==CPU) reference[i]=pixels[i];
        delta+=pixels[i]!=reference[i];
        area+=(pixels[i]&255)!=0;
        hash=(hash^pixels[i])*16777619u;
    }
    if (!mark("write") || fwrite(pixels,BYTES,1,frames)!=1 || fflush(frames)) return false;
    fprintf(logfile,"image,%d,%d,%d,%d,%08lx\n",images++,variant,area,delta,hash);
    if (delta || area!=expected) {
        mark("image mismatch");
        return false;
    }
    return mark("image OK");
}

static bool measure(void)
{
    float prep[10]={0},cpu[10],queue[10],elapsed[10];
    if (!mark("benchmark")) return false;
    for (int i=-3;i<10;i++) {
        u64 start;
        if (!draw(i<0?NULL:&prep[i],&start) || !begin("timeout benchmark")) return false;
        if (i>=0) {
            elapsed[i]=(svcGetSystemTick()-start)*(1000.f/SYSCLOCK_ARM11);
            cpu[i]=C3D_GetProcessingTime();
            queue[i]=C3D_GetDrawingTime();
        }
        C3D_FrameEnd(0);
    }
    for (int i=0;i<10;i++)
        fprintf(logfile,"time,%d,%.6f,%.6f,%.6f,%.6f\n",i,prep[i],cpu[i],queue[i],elapsed[i]);
    samples+=10;
    return mark("block OK");
}

static bool experiment(int lod,int pct,bool probe,bool timed)
{
    static const int order[]={CPU,GS,CLIP,CLIP,CPU,GS,GS,CPU,CLIP};
    prepare(lod,pct,probe);
    fprintf(logfile,"test,%d,%d,%d,%d,%d\n",test,count,lod,pct,expected);
    // Probe objects are on screen: clipping cannot substitute for suppression.
    for (block=0;block<(probe?2:timed?9:3);block++) {
        variant=order[block];
        printf("\x1b[3;1HTest %02d   points %d   visible %d%%  \n"
               "LOD %2d (0=mixed)    %-6s %d  \n"
               "Path %-5s   images %d samples %d  \nSTART: cancel between draws\n",
               test+1,count,pct,lod,block<3?"image":"block",block<3?block+1:block-2,
               paths[variant],images,samples);
        fprintf(logfile,"begin,%d,%d\n",block,variant);
        if (!mark("setup") || !setup() || !(block<3?capture():measure())) return false;
    }
    fprintf(logfile,"pass,%d\n",test++);
    return mark("passed");
}

static bool run(int profile)
{
    if (profile==PROBE)
        return experiment(2,100,true,false) && experiment(0,100,true,false) &&
               experiment(0,50,true,false) && experiment(0,0,true,false);
    const int levels[]={2,8,16,0},pct[]={100,75,50,25,10,0};
    for (int l=0;l<4;l++) {
        if ((profile==LOD && levels[l]) || (profile==CULL && !levels[l])) continue;
        for (int i=0;i<6;i++)
            if (!experiment(levels[l],pct[i],false,profile!=CHECK)) return false;
    }
    return true;
}

static bool open_run(int profile)
{
    if (mkdir(ROOT,0777) && errno!=EEXIST) return false;
    for (unsigned i=1;;i++) {
        snprintf(folder,sizeof folder,ROOT "/run-%05u",i);
        if (!mkdir(folder,0777)) break;
        if (errno!=EEXIST || i>=99999) return false;
    }
    char path[128];
    snprintf(path,sizeof path,"%s/events.csv",folder);
    logfile=fopen(path,"w");
    snprintf(path,sizeof path,"%s/steps.csv",folder);
    steps=fopen(path,"w");
    snprintf(path,sizeof path,"%s/frames.bin",folder);
    frames=fopen(path,"wb");
    if (!logfile || !steps || !frames) return false;
    u8 model=255;
    if (R_SUCCEEDED(cfguInit())) { CFGU_GetSystemModel(&model); cfguExit(); }
    fprintf(logfile,"lab,4,%s,%s,%u,%llu\n",LAB_ID,profiles[profile],model,osGetTime());
    return mark("init");
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    int profile=PROBE;
    FILE *request=fopen(ROOT "/once.txt","r");
    if (request) {
        int ok=fscanf(request,"%d",&profile);
        fclose(request);
        if (remove(ROOT "/once.txt") || ok!=1 || profile<0 || profile>=PROFILES) {
            gfxExit();
            return 1;
        }
    } else {
        while (running()) {
            u32 k=hidKeysDown();
            if (k&KEY_RIGHT) profile=(profile+1)%PROFILES;
            if (k&KEY_LEFT) profile=(profile+PROFILES-1)%PROFILES;
            printf("\x1b[HOpenSK Lab 4  %s\nPoint GS: culling and LOD\n\n"
                   "Left/Right: %-6s\nStart with probe (8 images).\n"
                   "Check: 1000 points, images only\nCull: fixed LOD   Lod: mixed\n"
                   "All: both benchmarks\n\nExperimental: GPU may hang.\nKeep SD inserted.\n"
                   "A: run    START: exit\n",LAB_ID,profiles[profile]);
            if (k&KEY_A) break;
            gspWaitForVBlank();
        }
        if (stopped) { gfxExit(); return 0; }
    }
    printf("\x1b[2J\x1b[H");
    bool ready=open_run(profile) && init_gpu();
    printf("\x1b[H%s\n",folder);
    bool done=ready && run(profile);
    if (ready) {
        C3D_Fini();
        for (int i=0;i<2;i++) { shaderProgramFree(&program[i]); DVLB_Free(bin[i]); }
        linearFree(stream);
        linearFree(pixels);
    }
    if (frames && fclose(frames)) done=false;
    if (steps && fclose(steps)) done=false;
    const char *status=done?"complete":stopped?"cancelled":"error";
    if (logfile) {
        fprintf(logfile,"end,%s,%d,%d,%d\n",status,test,images,samples);
        if (fclose(logfile)) status="write error";
    }
    printf("\x1b[12;1H%s: %d tests\n%d images, %d samples\nSTART: exit\n",status,test,images,samples);
    while (running()) gspWaitForVBlank();
    gfxExit();
    return !done;
}
