/* One automatic run: perspective instancing, wind, sphere rejection and LOD. */
#include <3ds.h>
#include <citro3d.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define ROOT "sdmc:/OpenSK-Lab5"
#define BIN(n) extern u8 _binary_##n##_shbin_start[],_binary_##n##_shbin_end[]
#define PROGRAM(n) {_binary_##n##_shbin_start,_binary_##n##_shbin_end}
BIN(mesh5); BIN(expand5); BIN(cull5);
static const struct {u8 *start,*end;} binary[]={PROGRAM(mesh5),PROGRAM(expand5),PROGRAM(cull5)};
enum { INDEXED, EXPAND, CPU, GS, N=128, BYTES=N*N*4, CAP=512, TOTAL=15 };
static const char *path[]={"indexed","expand","cpu","gs"};
static const char *mode[]={"static","wind","walk"};
typedef struct {float pos[4],shape[4];} Point;
typedef struct {float pos[4],color[4];} Vertex;
typedef struct {
    Point points[CAP];
    u16 all[CAP],visible[CAP];
    Vertex vertices[CAP*12];
    u16 indices[CAP*18];
} Stream;
typedef struct {
    C3D_Mtx mvp;
    C3D_FVec plane[6];
    float wind,side;
} Pose;
static Pose poses[10];
static Stream *stream;
static C3D_RenderTarget *rt;
static DVLB_s *bin[3];
static shaderProgram_s program[3];
static u32 *pixels,ref[N*N],expanded[N*N];
static FILE *journal,*raw,*trace;
static char folder[80];
static int test,images,samples,skipped,variant,block,count,motion,static_indices;
static bool stopped;

static bool running(void)
{
    hidScanInput();
    if (!aptMainLoop() || (hidKeysDown()&KEY_START)) stopped=true;
    return !stopped;
}

static bool mark(const char *action)
{
    printf("\x1b[9;1H%-28s\n",action);
    fflush(stdout);
    fprintf(trace,"%llu,%d,%d,%s,%s\n",osGetTime(),test,block,path[variant],action);
    return !fflush(trace) && !ferror(trace) && !fflush(journal) && !ferror(journal);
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
    for (int i=0;i<3;i++) {
        bin[i]=DVLB_ParseFile((u32*)binary[i].start,binary[i].end-binary[i].start);
        if (!bin[i] || bin[i]->numDVLE!=(i?2:1) || R_FAILED(shaderProgramInit(&program[i])) ||
            R_FAILED(shaderProgramSetVsh(&program[i],&bin[i]->DVLE[0]))) return false;
        if (i && R_FAILED(shaderProgramSetGsh(&program[i],&bin[i]->DVLE[1],2))) return false;
    }
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
    C3D_DirtyTexEnv(env);
    return true;
}

static void camera(Pose *p,int frame)
{
    static const float wave[]={0,.5f,1,1,.5f,0,-.5f,-1,-1,-.5f};
    p->wind=motion?wave[frame]:0;
    p->side=motion?wave[(frame+2)%10]*.25f:0;
    C3D_Mtx proj,view;
    Mtx_PerspTilt(&proj,1.1f,C3D_AspectRatioTop,12,24000,false);
    Mtx_Identity(&view);
    if (motion==2) {
        view.r[0].w=frame*6-27;
        view.r[2].w=frame*8-36;
    }
    Mtx_Multiply(&p->mvp,&proj,&view);
    const C3D_FVec *r=p->mvp.r;
    // Clip range [-w,w] for XY and [-w,0] for Z.
    for (int i=0;i<3;i++) {
        p->plane[2*i]=FVec4_Add(r[3],r[i]);
        p->plane[2*i+1]=i==2?FVec4_Negate(r[2]):FVec4_Subtract(r[3],r[i]);
    }
    for (int i=0;i<6;i++) {
        C3D_FVec a=p->plane[i];
        p->plane[i]=FVec4_Scale(a,1/FVec3_Magnitude(a));
    }
}

static bool visible(const Pose *p,const float *v)
{
    for (int i=0;i<6;i++) {
        const C3D_FVec a=p->plane[i];
        if (a.x*v[0]+a.y*v[1]+a.z*v[2]+a.w < -v[3]) return false;
    }
    return true;
}

static int cards(const Pose *p,const Point *pt)
{
    float d=p->mvp.r[3].w-pt->pos[2];
    return d>480?1:d>280?2:3;
}

static int expand(const Pose *p)
{
    static const int order[]={0,1,2,0,3,2};
    int n=0;
    for (int i=0;i<count;i++) {
        const Point *pt=&stream->points[i];
        const float *s=pt->shape,*v=pt->pos;
        float dx[]={s[0],-s[1],(s[0]-s[1])*.75f};
        float dz[]={s[1],s[0],(s[1]+s[0])*.75f};
        float shift=p->wind*s[3]+p->side*s[1];
        int k=cards(p,pt);
        for (int j=0;j<k;j++,n++) {
            for (int a=0;a<4;a++) {
                int sign=a==1 || a==2?1:-1;
                bool top=a>=2;
                stream->vertices[4*n+a]=(Vertex){
                    {v[0]+(top?shift:0)+sign*dx[j],v[1]+(top?s[2]:0),v[2]+sign*dz[j],1},
                    {top?0:.5f,1,top?.5f:0,1}};
            }
            for (int a=0;a<6;a++) stream->indices[6*n+a]=4*n+order[a];
        }
    }
    return n*6;
}

static void prepare(int spread)
{
    for (int f=0;f<10;f++) camera(&poses[f],f);
    for (int i=0;i<count;i++) {
        static const int axis[][2]={{8,0},{6,5},{5,-6},{7,3},{4,7},{7,-3}};
        int type=test==0?0:(i/3)%3;
        int angle=test==0?0:(i*5+i/7)%6;
        float scale=test==0?1:.75f+.25f*((i/5)%3);
        float depth=test==0?192:160+(i*83)%480;
        float x=((i*73+19)%127-63)*depth/80;
        float y=((i*53+23)%113-56)*depth/110-16;
        if (spread && i%4!=0) {
            // Exercise each outside plane as well as spheres straddling a side.
            switch ((i/4+i%4)%7) {
                case 0:x=depth*2;break;
                case 1:x=-depth*2;break;
                case 2:y=depth;break;
                case 3:y=-depth;break;
                case 4:depth=-128;break;
                case 5:depth=24576;break;
                default:x=depth+4;break;
            }
        }
        float width=scale*(type==1?1.5f:1),height=scale*(type==0?28:type==1?20:40);
        stream->points[i]=(Point){{x,y,-depth,height+16},
            {axis[angle][0]*width,axis[angle][1]*width,height,((i*7)%13-6)*scale}};
        stream->all[i]=i;
    }
    static_indices=expand(&poses[0]);
    GSPGPU_FlushDataCache(stream,sizeof *stream);
    // CPU prediction, outside the timed blocks. No hardware counters implied.
    for (int f=0;f<10;f++) {
        int levels[3]={0},rejected=0;
        for (int i=0;i<count;i++) {
            const Point *pt=&stream->points[i];
            if (visible(&poses[f],pt->pos)) levels[cards(&poses[f],pt)-1]++;
            else rejected++;
        }
        fprintf(journal,"bounds,%d,%d,%d,%d,%d\n",f,rejected,levels[0],levels[1],levels[2]);
    }
}

static bool setup(void)
{
    C3D_BindProgram(&program[variant==INDEXED?0:variant==GS?2:1]);
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    C3D_BufInfo *info=C3D_GetBufInfo();
    AttrInfo_Init(attrs);
    BufInfo_Init(info);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,4);
    AttrInfo_AddLoader(attrs,1,GPU_FLOAT,4);
    if (variant==INDEXED) return BufInfo_Add(info,stream->vertices,sizeof(Vertex),2,0x10)>=0;
    return BufInfo_Add(info,stream->points,sizeof(Point),2,0x10)>=0;
}

static bool draw(int frame,float *timing)
{
    if (!running() || !begin("timeout before draw")) return false;
    const Pose *p=&poses[frame];
    u64 start=svcGetSystemTick();
    int n=count;
    u16 *idx=stream->all;
    if (variant==INDEXED) {
        n=motion?expand(p):static_indices;
        idx=stream->indices;
        C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,0,&p->mvp);
    } else {
        if (variant==CPU) {
            n=0;
            idx=stream->visible;
            for (int i=0;i<count;i++)
                if (visible(p,stream->points[i].pos)) idx[n++]=i;
        }
        C3D_FVUnifMtx4x4(GPU_GEOMETRY_SHADER,0,&p->mvp);
        if (variant==GS) memcpy(C3D_FVUnifWritePtr(GPU_GEOMETRY_SHADER,4,6),p->plane,sizeof p->plane);
        C3D_FVUnifSet(GPU_GEOMETRY_SHADER,10,480,280,.75f,p->wind);
        C3D_FVUnifSet(GPU_GEOMETRY_SHADER,11,0,1,.5f,1);
        C3D_FVUnifSet(GPU_GEOMETRY_SHADER,12,p->side,0,0,0);
    }
    if (timing) timing[0]=(svcGetSystemTick()-start)*(1000.f/SYSCLOCK_ARM11);
    C3D_RenderTargetClear(rt,C3D_CLEAR_ALL,0,0);
    if (n) {
        C3D_FrameDrawOn(rt);
        C3D_DrawElements(variant==INDEXED?GPU_TRIANGLES:GPU_GEOMETRY_PRIM,n,C3D_UNSIGNED_SHORT,idx);
    }
    C3D_FrameEnd(0);
    if (!begin("timeout draw")) return false;
    if (timing) {
        timing[3]=(svcGetSystemTick()-start)*(1000.f/SYSCLOCK_ARM11);
        timing[1]=C3D_GetProcessingTime();
        timing[2]=C3D_GetDrawingTime();
    } else {
        if (!mark("transfer")) { C3D_FrameEnd(0); return false; }
        C3D_SyncDisplayTransfer(rt->frameBuf.colorBuf,GX_BUFFER_DIM(N,N),pixels,
            GX_BUFFER_DIM(N,N),GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
            GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
    }
    C3D_FrameEnd(0);
    return true;
}

static bool near_color(u32 a,u32 b)
{
    if ((a&255)!=(b&255) || !(a&255)) return false;
    for (int shift=8;shift<=24;shift+=8) {
        int diff=(int)((a>>shift)&255)-(int)((b>>shift)&255);
        if (diff < -1 || diff > 1) return false;
    }
    return true;
}

static bool capture(int frame,bool *ok)
{
    if (!mark("draw") || !draw(frame,NULL) || !begin("timeout transfer")) return false;
    C3D_FrameEnd(0);
    GSPGPU_InvalidateDataCache(pixels,BYTES);
    int area=0,delta=0,invalid=0,gs_delta=0;
    u32 hash=2166136261u;
    for (int i=0;i<N*N;i++) {
        if (variant==INDEXED) ref[i]=pixels[i];
        if (variant==EXPAND) expanded[i]=pixels[i];
        if (variant>=CPU) gs_delta+=pixels[i]!=expanded[i];
        if (pixels[i]!=ref[i]) {
            delta++;
            invalid+=!near_color(pixels[i],ref[i]);
        }
        area+=(pixels[i]&255)!=0;
        hash=(hash^pixels[i])*16777619u;
    }
    if (!mark("write") || fwrite(pixels,BYTES,1,raw)!=1 || fflush(raw)) return false;
    fprintf(journal,"image,%d,%d,%d,%d,%d,%08lx,%d,%d\n",images++,frame,variant,area,delta,hash,invalid,gs_delta);
    if (!area || invalid || gs_delta || delta*100>area) *ok=false;
    return mark(*ok?"image OK":"check image");
}

static bool measure(void)
{
    float values[10][4],warm[4];
    if (!mark("benchmark")) return false;
    for (int i=-3;i<10;i++)
        if (!draw((i+10)%10,i<0?warm:values[i])) return false;
    for (int i=0;i<10;i++)
        fprintf(journal,"time,%d,%.6f,%.6f,%.6f,%.6f\n",i,values[i][0],values[i][1],values[i][2],values[i][3]);
    samples+=10;
    return mark("block OK");
}

static bool experiment(int spread)
{
    static const int order[]={INDEXED,EXPAND,CPU,GS,GS,CPU,EXPAND,INDEXED};
    int checks=motion?8:4;
    bool ok=true;
    fprintf(journal,"test,%d,%s,%d,%d\n",test,mode[motion],count,spread);
    if (!mark("prepare")) return false;
    prepare(spread);
    for (block=0;block<checks+(test<3?0:8);block++) {
        bool capture_now=block<checks;
        if (!capture_now && !ok) break;
        variant=capture_now?block%4:order[block-checks];
        printf("\x1b[3;1HTest %02d/%d  %-7s %3d  %-7s\n"
               "%-6s %d   %-8s    \nImages %d  Samples %d  Skipped %d   \n"
               "START: cancel between draws\n",test+1,TOTAL,mode[motion],count,spread?"wide":"central",
               capture_now?"image":"block",capture_now?block+1:block-checks+1,path[variant],images,samples,skipped);
        fprintf(journal,"begin,%d,%d\n",block,variant);
        if (!mark("setup") || !setup() || !(capture_now?capture(block<4?0:7,&ok):measure())) return false;
    }
    if (!ok) skipped++;
    fprintf(journal,"%s,%d\n",ok?"pass":"skip",test);
    return mark(ok?"passed":"skipped");
}

static bool run(void)
{
    for (test=0;test<TOTAL;test++) {
        motion=test<3?(test==2?2:0):(test-3)/4;
        count=test<3?32:((test-3)%4<2?128:CAP);
        if (!experiment(test<3?test==2:(test-3)%2)) return false;
    }
    return true;
}

static bool open_run(void)
{
    if (mkdir(ROOT,0777) && errno!=EEXIST) return false;
    for (unsigned i=1;;i++) {
        snprintf(folder,sizeof folder,ROOT "/run-%05u",i);
        if (!mkdir(folder,0777)) break;
        if (errno!=EEXIST || i>=99999) return false;
    }
    char name[128];
    snprintf(name,sizeof name,"%s/events.csv",folder);
    journal=fopen(name,"w");
    snprintf(name,sizeof name,"%s/steps.csv",folder);
    trace=fopen(name,"w");
    snprintf(name,sizeof name,"%s/frames.bin",folder);
    raw=fopen(name,"wb");
    if (!journal || !trace || !raw) return false;
    u8 model=255;
    if (R_SUCCEEDED(cfguInit())) { CFGU_GetSystemModel(&model); cfguExit(); }
    fprintf(journal,"lab,5.1,%s,all,%u,%llu\n",LAB_ID,model,osGetTime());
    return mark("init");
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    FILE *request=fopen(ROOT "/once.txt","r");
    if (request) {
        char command[8]={0};
        bool valid=fscanf(request,"%7s",command)==1 && !strcmp(command,"all");
        fclose(request);
        if (remove(ROOT "/once.txt") || !valid) { gfxExit(); return 1; }
    } else {
        printf("OpenSK Lab 5.1  %s\n\nOne run: probes + benchmarks\n"
               "Grass / wind / camera / LOD\n15 tests, 4 paths\n\n"
               "Experimental: GPU may hang.\nKeep SD inserted.\n\nA: run all   START: exit\n",LAB_ID);
        while (running()) {
            if (hidKeysDown()&KEY_A) break;
            gspWaitForVBlank();
        }
        if (stopped) { gfxExit(); return 0; }
    }
    printf("\x1b[2J\x1b[H");
    bool ready=open_run() && init_gpu();
    printf("\x1b[H%s\n",folder);
    bool done=ready && run();
    if (ready) {
        C3D_Fini();
        for (int i=0;i<3;i++) { shaderProgramFree(&program[i]); DVLB_Free(bin[i]); }
        linearFree(stream);
        linearFree(pixels);
    }
    if (raw && fclose(raw)) done=false;
    if (trace && fclose(trace)) done=false;
    const char *status=done?"complete":stopped?"cancelled":"error";
    if (journal) {
        fprintf(journal,"end,%s,%d,%d,%d,%d\n",status,test,images,samples,skipped);
        if (fclose(journal)) status="write error";
    }
    printf("\x1b[12;1H%s: %d tests\n%d images, %d samples\nSkipped %d\nSTART: exit\n",
           status,test,images,samples,skipped);
    while (running()) gspWaitForVBlank();
    gfxExit();
    return !done || skipped;
}
