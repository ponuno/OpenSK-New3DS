/* Lab 6: identical textured grass with wind in VS or Point GS. */
#include <3ds.h>
#include <citro3d.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "assets6.h"

#define ROOT "sdmc:/OpenSK-Lab6"
#define BIN(n) extern u8 _binary_##n##_shbin_start[],_binary_##n##_shbin_end[]
BIN(wind6); BIN(grass6);
enum { N=128, BYTES=N*N*4, CAP=384, TOTAL=15, CMDS=256*1024 };
static const char *names[]={"VS","GS","VS swap","GS swap"};
typedef struct {float xyzw[4];} Point;
typedef struct {int plant,point,vertex,index,n;} Batch;
static Batch batches[24];
static C3D_Mtx poses[10];
static Vertex *vertices;
static Point *points;
static u16 *indices,*ids;
static DVLB_s *bin[4];
static shaderProgram_s program[4];
static C3D_RenderTarget *rt;
static u32 *pixels,ref[2][N*N];
static FILE *journal,*raw,*trace;
static char folder[80];
static int test,images,samples,variant,block,count,draws,mismatch,animated;
static bool stopped;

static bool running(void)
{
    hidScanInput();
    if (!aptMainLoop() || (hidKeysDown()&KEY_START)) stopped=true;
    return !stopped;
}

static bool mark(const char *action)
{
    printf("\x1b[9;1H%-30s\n",action);
    fflush(stdout);
    fprintf(trace,"%llu,%d,%d,%d,%s\n",osGetTime(),test,block,variant,action);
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
    if (!C3D_Init(CMDS)) return false;
    rt=C3D_RenderTargetCreate(N,N,GPU_RB_RGBA8,GPU_RB_DEPTH24_STENCIL8);
    pixels=linearAlloc(BYTES);
    if (!rt || !pixels) return false;
    GSPGPU_FlushDataCache(pixels,BYTES);
    u32 start=linearSpaceFree();
    for (int i=0;i<3;i++) {
        printf("\x1b[3;1HLoading Tamriel grass %d  \n",types[i]);
        if (!mark("assets") || !load_plant(i)) {
            mark("Check OpenSK packs / maps58");
            return false;
        }
        fprintf(journal,"asset,%d,%d,%d,%016llx\n",types[i],plants[i].nv,plants[i].alpha,plants[i].key);
    }
    u32 textures=start-linearSpaceFree();
    start=linearSpaceFree();
    vertices=linearAlloc(CAP*16*sizeof(Vertex));
    indices=linearAlloc(CAP*24*sizeof(u16));
    u32 mesh=start-linearSpaceFree();
    start=linearSpaceFree();
    points=linearAlloc(CAP*sizeof(Point));
    ids=linearAlloc(CAP*sizeof(u16));
    if (!vertices || !indices || !points || !ids) return false;
    fprintf(journal,"linear,%lu,%lu,%lu,%d\n",textures,mesh,start-linearSpaceFree(),CMDS);
    if (!mark("shaders")) return false;
    for (int i=0;i<4;i++) {
        // Distinct DVLP pointers make Citro3D upload identical code on a switch.
        bool gs=i&1;
        u8 *a=gs?_binary_grass6_shbin_start:_binary_wind6_shbin_start;
        u8 *b=gs?_binary_grass6_shbin_end:_binary_wind6_shbin_end;
        bin[i]=DVLB_ParseFile((u32*)a,b-a);
        if (!bin[i] || bin[i]->numDVLE!=(gs?2:1) || R_FAILED(shaderProgramInit(&program[i])) ||
            R_FAILED(shaderProgramSetVsh(&program[i],&bin[i]->DVLE[0]))) return false;
        if (gs && R_FAILED(shaderProgramSetGsh(&program[i],&bin[i]->DVLE[1],1))) return false;
    }
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    C3D_DirtyTexEnv(env);
    return true;
}

static void prepare(void)
{
    C3D_Mtx proj,view;
    Mtx_PerspTilt(&proj,1.1f,C3D_AspectRatioTop,12,24000,false);
    for (int i=0;i<10;i++) {
        Mtx_Identity(&view);
        if (animated) {
            view.r[0].w=i*3-12;
            view.r[2].w=i*4-16;
        }
        Mtx_Multiply(&poses[i],&proj,&view);
    }
    int nv=0,ni=0,np=0;
    for (int d=0;d<draws;d++) {
        int id=test<3?test:d%3;
        const Plant *p=&plants[id];
        batches[d]=(Batch){id,np,nv,ni,count/draws};
        for (int j=0;j<count/draws;j++,np++) {
            // Same plant positions for every batch partition.
            int i=test<3?j:3*((d/3)*(count/draws)+j)+id;
            int depth=180+(i*83)%490;
            Point pt={{((i*73+19)%127-63)*depth/80,((i*53+23)%113-56)*depth/115-22,
                       -depth,(i*7)%13-6}};
            points[np]=pt;
            ids[np]=j;
            for (int a=0;a<p->nv;a++) {
                Vertex v=p->local[a];
                for (int k=0;k<3;k++) v.pos[k]+=pt.xyzw[k];
                v.pos[3]*=pt.xyzw[3];
                vertices[nv++]=v;
            }
            for (int a=0;a<p->nv/4;a++) {
                static const int order[]={0,1,2,0,3,2};
                for (int k=0;k<6;k++) indices[ni++]=j*p->nv+a*4+order[k];
            }
        }
    }
    fprintf(journal,"test,%d,%d,%d,%d,%zu,%zu\n",test,count,animated,draws,
            nv*sizeof(Vertex)+ni*sizeof(u16),np*(sizeof(Point)+sizeof(u16)));
    GSPGPU_FlushDataCache(vertices,nv*sizeof(Vertex));
    GSPGPU_FlushDataCache(indices,ni*sizeof(u16));
    GSPGPU_FlushDataCache(points,np*sizeof(Point));
    GSPGPU_FlushDataCache(ids,np*sizeof(u16));
}

static bool submit(int frame)
{
    static const float wave[]={0,.5f,1,1,.5f,0,-.5f,-1,-1,-.5f};
    int gs=variant&1;
    GPU_SHADER_TYPE unit=gs?GPU_GEOMETRY_SHADER:GPU_VERTEX_SHADER;
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,4);
    if (!gs) AttrInfo_AddLoader(attrs,1,GPU_FLOAT,4);
    for (int d=0;d<draws;d++) {
        const Batch *b=&batches[d];
        const Plant *p=&plants[b->plant];
        C3D_BindProgram(&program[gs+(variant>=2 && (d&1)?2:0)]);
        C3D_FVUnifMtx4x4(unit,0,&poses[frame]);
        C3D_FVUnifSet(unit,4,animated?wave[frame]:0,0,0,0);
        C3D_TexBind(0,(C3D_Tex*)&p->tex);
        C3D_AlphaTest(true,GPU_GREATER,p->alpha);
        C3D_BufInfo *buf=C3D_GetBufInfo();
        BufInfo_Init(buf);
        if (gs) {
            C3D_BoolUnifSet(unit,0x68,p->nv==12);
            for (int j=0;j<p->nv;j++) {
                const float *v=p->local[j].pos,*u=p->local[j].uv;
                C3D_FVUnifSet(unit,5+2*j,v[0],v[1],v[2],v[3]);
                C3D_FVUnifSet(unit,6+2*j,u[0],u[1],u[2],1);
            }
            if (BufInfo_Add(buf,points+b->point,sizeof(Point),1,0)<0) return false;
            C3D_DrawElements(GPU_GEOMETRY_PRIM,b->n,C3D_UNSIGNED_SHORT,ids+b->point);
        } else {
            if (BufInfo_Add(buf,vertices+b->vertex,sizeof(Vertex),2,0x10)<0) return false;
            C3D_DrawElements(GPU_TRIANGLES,b->n*p->nv*3/2,C3D_UNSIGNED_SHORT,indices+b->index);
        }
    }
    return true;
}

static bool draw(int frame,float *timing)
{
    if (!running() || !begin("timeout before draw")) return false;
    u64 start=svcGetSystemTick();
    C3D_RenderTargetClear(rt,C3D_CLEAR_ALL,0,0);
    C3D_FrameDrawOn(rt);
    bool ok=submit(frame);
    C3D_FrameEnd(0);
    if (!begin("timeout draw")) return false;
    if (timing) {
        timing[3]=(svcGetSystemTick()-start)*(1000.f/SYSCLOCK_ARM11);
        timing[0]=C3D_GetCmdBufUsage();
        timing[1]=C3D_GetProcessingTime();
        timing[2]=C3D_GetDrawingTime();
    } else {
        if (!mark("transfer")) { C3D_FrameEnd(0); return false; }
        C3D_SyncDisplayTransfer(rt->frameBuf.colorBuf,GX_BUFFER_DIM(N,N),pixels,
            GX_BUFFER_DIM(N,N),GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
            GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
    }
    C3D_FrameEnd(0);
    return ok;
}

static bool capture(int frame,bool *ok)
{
    if (!mark("draw") || !draw(frame,NULL) || !begin("timeout transfer")) return false;
    C3D_FrameEnd(0);
    GSPGPU_InvalidateDataCache(pixels,BYTES);
    int area=0,delta=0,mask=0,swap=0,peak=0;
    u32 hash=2166136261u;
    for (int i=0;i<N*N;i++) {
        u32 a=pixels[i];
        if (variant<2) ref[variant][i]=a;
        u32 b=ref[0][i];
        area+=(a&255)!=0;
        delta+=a!=b;
        mask+=!!(a&255)!=!!(b&255);
        swap+=a!=ref[variant&1][i];
        if (a!=b) for (int s=0;s<32;s+=8) {
            int diff=abs((int)((a>>s)&255)-(int)((b>>s)&255));
            if (diff>peak) peak=diff;
        }
        hash=(hash^a)*16777619u;
    }
    if (!mark("write") || fwrite(pixels,BYTES,1,raw)!=1 || fflush(raw)) return false;
    fprintf(journal,"image,%d,%d,%d,%d,%d,%d,%d,%d,%08lx\n",
            images++,frame,variant,area,delta,mask,swap,peak,hash);
    if (!area || mask || swap || peak>1 || delta*100>area) *ok=false;
    return mark(*ok?"image OK":"review image");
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

static bool run(void)
{
    static const int partitions[]={3,6,12};
    static const int order[]={0,1,2,3,3,2,1,0};
    for (test=0;test<TOTAL;test++) {
        animated=test>=9;
        count=test<3?24:(test-3)%6<3?96:CAP;
        draws=test<3?1:partitions[(test-3)%3];
        bool ok=true;
        int checks=animated?8:4;
        prepare();
        for (block=0;block<checks+(test<3?0:8);block++) {
            bool picture=block<checks;
            variant=picture?block%4:order[block-checks];
            printf("\x1b[3;1HTest %02d/%d   %3d plants  %2d draws    \n"
                   "%-6s %-6s %d  %-8s    \nImages %d  Samples %d  Review %d   \n"
                   "START: cancel between draws\n",test+1,TOTAL,count,draws,animated?"wind":"static",
                   picture?"image":"block",picture?block+1:block-checks+1,names[variant],images,samples,mismatch);
            fprintf(journal,"begin,%d,%d\n",block,variant);
            if (!mark("setup") || !(picture?capture(block<4?0:7,&ok):measure())) return false;
        }
        mismatch+=!ok;
        fprintf(journal,"%s,%d\n",ok?"pass":"review",test);
        if (!mark(ok?"passed":"review")) return false;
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
    fprintf(journal,"lab,6,%s,all,%u,%llu\n",LAB_ID,model,osGetTime());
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
        printf("OpenSK Lab 6  %s\n\nOne run: Tamriel grass 1/2/17\n"
               "VS / Point GS / program changes\n15 tests, 4 paths\n\n"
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
        for (int i=0;i<4;i++) { shaderProgramFree(&program[i]); DVLB_Free(bin[i]); }
        for (int i=0;i<3;i++) C3D_TexDelete(&plants[i].tex);
        linearFree(vertices); linearFree(indices); linearFree(points); linearFree(ids);
        linearFree(pixels);
    }
    if (raw && fclose(raw)) done=false;
    if (trace && fclose(trace)) done=false;
    const char *status=done?"complete":stopped?"cancelled":"error";
    if (journal) {
        fprintf(journal,"end,%s,%d,%d,%d,%d\n",status,test,images,samples,mismatch);
        if (fclose(journal)) status="write error";
    }
    printf("\x1b[12;1H%s: %d tests\n%d images, %d samples\nReview %d\nSTART: exit\n",
           status,test,images,samples,mismatch);
    while (running()) gspWaitForVBlank();
    gfxExit();
    return !done || mismatch;
}
