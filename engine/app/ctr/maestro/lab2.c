/* Lab 2: equal input streams for EMIT, explicit cache/area controls. */
#include <3ds.h>
#include <citro3d.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define ROOT "sdmc:/OpenSK-Lab2"
#define BIN(n) extern u8 _binary_##n##_shbin_start[],_binary_##n##_shbin_end[]
#define PROGRAM(n,s) {#n,_binary_##n##_shbin_start,_binary_##n##_shbin_end,s}
BIN(f2); BIN(p2); BIN(v2); BIN(blade); BIN(burst1); BIN(burst4); BIN(burst16); BIN(plain);
enum { FIXED, POINT, VARIABLE, BLADE, ONE, FOUR, SIXTEEN, PLAIN, PROGRAMS };
static const struct { const char *name; u8 *start,*end; int stride; } binaries[]={
    PROGRAM(f2,1),PROGRAM(p2,3),PROGRAM(v2,1),PROGRAM(blade,1),
    PROGRAM(burst1,1),PROGRAM(burst4,1),PROGRAM(burst16,1),PROGRAM(plain,0)
};
enum { CHECK, AREA, CACHE, LENGTH, BURST, GRASS, SWITCH, ALL, REMAINING, PROFILES };
static const char *groups[]={"check","area","cache","length","burst","grass","switch","all","remaining"};
static const int totals[]={27,15,4,2,3,3,9,36,17};
enum { N=64, PIXELS=N*N, BYTES=4*PIXELS, MAX_PAIRS=2048, WARM=3, SAMPLES=10 };
typedef struct {
    float v[4*MAX_PAIRS][4];
    u16 idx[20*MAX_PAIRS];
} Mesh;
typedef struct {
    int from,to,n,split;
    bool reuse;
} Draw;
typedef struct { int kind,p,q,size,pairs; } Test;
static Mesh *mesh;
static DVLB_s *bin[PROGRAMS];
static shaderProgram_s program[PROGRAMS];
static C3D_RenderTarget *rt;
static u32 *pixels,ref[PIXELS];
static FILE *journal,*raw;
static char folder[80];
static int sequence,invalid,different,samples,tests;
static bool stopped;
static u64 started;
static int total;

static void progress(Test t,const char *phase,int step,int variant)
{
    unsigned elapsed=(unsigned)((osGetTime()-started)/1000);
    printf("\x1b[5;1HTest %02d/%02d  %3d%%   %02u:%02u    \n"
           "%-9s %-7s -> %-7s  \n"
           "Size %2d   Count %4d           \n"
           "%-8s %d   Variant %c           \n"
           "Images %d  Samples %d           \n"
           "START: cancel between draws\n",
           tests,total,(tests-1)*100/total,elapsed/60,elapsed%60,
           groups[t.kind],binaries[t.p].name,binaries[t.q].name,
           t.size,t.pairs,phase,step,'A'+variant,sequence,samples);
    fflush(stdout);
}

static bool running(void)
{
    if (!aptMainLoop()) stopped=true;
    hidScanInput();
    if (hidKeysDown()&KEY_START) stopped=true;
    return !stopped;
}

static bool init_gpu(void)
{
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
    rt=C3D_RenderTargetCreate(N,N,GPU_RB_RGBA8,-1);
    pixels=linearAlloc(BYTES);
    mesh=linearAlloc(sizeof *mesh);
    if (!rt || !pixels || !mesh) return false;
    GSPGPU_FlushDataCache(pixels,BYTES);
    for (int p=0;p<PROGRAMS;p++) {
        bin[p]=DVLB_ParseFile((u32*)binaries[p].start,binaries[p].end-binaries[p].start);
        if (!bin[p] || bin[p]->numDVLE!=(p==PLAIN?1:2) ||
            R_FAILED(shaderProgramInit(&program[p])) ||
            R_FAILED(shaderProgramSetVsh(&program[p],&bin[p]->DVLE[0]))) return false;
        if (p!=PLAIN && R_FAILED(shaderProgramSetGsh(&program[p],&bin[p]->DVLE[1],binaries[p].stride)))
            return false;
    }
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,4);
    C3D_BufInfo *info=C3D_GetBufInfo();
    BufInfo_Init(info);
    if (BufInfo_Add(info,mesh->v,16,1,0)<0) return false;
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
    return true;
}

static void vertex(int i,int x,int y,bool marker)
{
    mesh->v[i][0]=x/32.f; mesh->v[i][1]=y/32.f;
    mesh->v[i][2]=marker?.5f:-.5f; mesh->v[i][3]=1;
}

static void triangle(Draw *d,int shader,int length,int base,int corner,bool collapse)
{
    if (shader==VARIABLE) mesh->idx[d->n++]=length;
    mesh->idx[d->n++]=base;
    mesh->idx[d->n++]=base+!collapse;
    mesh->idx[d->n++]=base+corner;
    for (int i=3;i<length;i++) mesh->idx[d->n++]=base;
}

/* A and B have identical indices except where the index stream itself
 * is under test. Switch B also substitutes a dummy edge as a witness. */
static Draw prepare(Test t,int variant)
{
    Draw d={t.p,t.q,0,0,variant==1};
    if (t.kind==GRASS || t.kind==BURST) {
        d.from=variant?t.q:t.p;
        d.reuse=t.kind==BURST && variant;
        int points=t.kind==GRASS?t.pairs:t.pairs/t.size;
        for (int j=0;j<points;j++) {
            int x=(j%8)*8-28,y=((j/8)%8)*8-28;
            if (d.from==PLAIN) {
                vertex(4*j,x-2,y-3,false);
                vertex(4*j+1,x+1,y+3,false);
                vertex(4*j+2,x+2,y-3,false);
                vertex(4*j+3,x,y+3,false);
                triangle(&d,PLAIN,3,4*j,2,false);
                triangle(&d,PLAIN,3,4*j,3,false);
            } else {
                vertex(j,x,y,false);
                mesh->idx[d.n++]=j;
            }
        }
    } else {
        int r=t.kind==LENGTH?1:t.size/2;
        int length=t.kind==LENGTH && variant?t.size:3;
        if (t.kind==CACHE || t.kind==LENGTH) d.reuse=false;
        for (int j=0;j<t.pairs;j++) {
            int base=t.kind==CACHE && variant?4*j:0;
            vertex(base,-r,-r,false); vertex(base+1,r,r,false);
            vertex(base+2,-r,r,false); vertex(base+3,r,-r,true);
            triangle(&d,t.p,length,base,2,false);
            if (t.kind==SWITCH) d.split=d.n;
            triangle(&d,t.q,length,base,3,t.kind==SWITCH && variant!=0);
        }
    }
    GSPGPU_FlushDataCache(mesh,sizeof *mesh);
    return d;
}

static void draw(int p,bool reuse,int count,const u16 *idx)
{
    C3D_BindProgram(&program[p]);
    if (p!=PLAIN) C3D_BoolUnifSet(GPU_GEOMETRY_SHADER,0x68,reuse);
    C3D_DrawElements(p==PLAIN?GPU_TRIANGLES:GPU_GEOMETRY_PRIM,count,C3D_UNSIGNED_SHORT,idx);
}

static bool submit(Draw d)
{
    if (!C3D_FrameBegin(0)) return false;
    C3D_RenderTargetClear(rt,C3D_CLEAR_COLOR,0,0);
    C3D_FrameDrawOn(rt);
    draw(d.from,d.reuse,d.split?d.split:d.n,mesh->idx);
    if (d.split) draw(d.to,d.reuse,d.n-d.split,mesh->idx+d.split);
    C3D_FrameEnd(0);
    return true;
}

static bool sync_log(void) { return fflush(journal)==0 && !ferror(journal); }

static bool capture(Test t,int variant)
{
    progress(t,"Image",variant+1,variant);
    fprintf(journal,"begin,%d,%d\n",sequence,variant);
    if (!sync_log() || !running()) return false;
    if (t.kind==BURST) {
        /* One invocation per grid cell. Add 16 green per hit so losing
         * an intermediate triangle is visible even under overdraw. */
        t.pairs=64*t.size;
        C3D_TexEnv *env=C3D_GetTexEnv(0);
        C3D_TexEnvSrc(env,C3D_Both,GPU_CONSTANT,0,0);
        C3D_TexEnvColor(env,0xff001000);
        C3D_DirtyTexEnv(env);
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ONE,GPU_ONE,GPU_ZERO);
    }
    if (!submit(prepare(t,variant))) return false;
    C3D_SyncDisplayTransfer(rt->frameBuf.colorBuf,GX_BUFFER_DIM(N,N),pixels,
        GX_BUFFER_DIM(N,N),GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
        GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
    GSPGPU_InvalidateDataCache(pixels,BYTES);
    if (t.kind==BURST) {
        C3D_TexEnv *env=C3D_GetTexEnv(0);
        C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
        C3D_DirtyTexEnv(env);
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    }
    int covered=0,delta=0;
    u32 checksum=2166136261u;
    for (int i=0;i<PIXELS;i++) {
        u32 value=pixels[i];
        checksum=(checksum^value)*16777619u;
        covered+=(value&255)==255;
        if (t.kind==BURST && value && value!=(((u32)(t.size==1?16:8*t.size)<<16)|255))
            invalid++;
        if (variant==0) ref[i]=value;
        else delta+=value!=ref[i];
    }
    if (variant==0) {
        if (t.kind==GRASS) invalid+=covered<500 || covered>1800;
        else if (t.kind==BURST) invalid+=t.size==1?(covered<64 || covered>192):covered!=256;
        else invalid+=covered!=(t.kind==LENGTH?4:t.size*t.size);
    }
    if (variant==2 && (delta<1900 || delta>2200 || covered+delta!=PIXELS)) invalid++;
    if (variant==1 && delta) different++;
    if (fwrite(pixels,BYTES,1,raw)!=1 || fflush(raw)) return false;
    fprintf(journal,"image,%d,%d,%d,%08lx\n",sequence++,covered,delta,checksum);
    return sync_log();
}

static bool block(Test t,int variant,int order)
{
    progress(t,"Block",order+1,variant);
    Draw d=prepare(t,variant);
    fprintf(journal,"block,%d,%d,%d\n",order,variant,d.n);
    if (!sync_log()) return false;
    float cpu[SAMPLES],gpu[SAMPLES],usage[SAMPLES];
    for (int i=-WARM;i<SAMPLES;i++) {
        if (!running() || !submit(d) || !C3D_FrameBegin(0)) return false;
        if (i>=0) {
            cpu[i]=C3D_GetProcessingTime();
            gpu[i]=C3D_GetDrawingTime();
            usage[i]=C3D_GetCmdBufUsage();
        }
        C3D_FrameEnd(0);
    }
    for (int i=0;i<SAMPLES;i++)
        fprintf(journal,"time,%d,%.6f,%.6f,%.6f\n",i,cpu[i],gpu[i],usage[i]);
    samples+=SAMPLES;
    return sync_log();
}

static bool experiment(Test t,bool timed)
{
    int before=invalid+different;
    fprintf(journal,"test,%d,%s,%s,%s,%d,%d\n",tests++,groups[t.kind],
            binaries[t.p].name,binaries[t.q].name,t.size,t.pairs);
    if (!capture(t,0) || !capture(t,1)) return false;
    if (t.kind==SWITCH) return capture(t,2);
    if (invalid+different!=before) {
        fprintf(journal,"skip,%d\n",tests-1);
        return sync_log();
    }
    if (timed) for (int i=0;i<4;i++)
        if (!block(t,i==1 || i==2,i)) return false;
    return true;
}

static bool run(int profile)
{
    total=totals[profile];
    started=osGetTime();
    for (int g=AREA;g<=SWITCH;g++) {
        if (profile==REMAINING && g<LENGTH) continue;
        if (profile!=REMAINING && profile!=ALL && profile!=CHECK && profile!=g) continue;
        if (profile==CHECK && g==SWITCH) continue;
        bool timed=profile!=CHECK;
        if (g==AREA || g==CACHE) {
            for (int p=FIXED;p<=VARIABLE;p++) for (int count=128;count<=MAX_PAIRS;count*=16) {
                /* Hardware run 1 stopped during the first unique-index
                 * variable primitive draw. Quarantine both sizes. */
                if (g==CACHE && p==VARIABLE) continue;
                int last=g==CACHE?2:count==128?32:8;
                for (int size=2;size<=last;size*=4)
                    if (!experiment((Test){g,p,p,size,count},timed)) return false;
            }
        } else if (g==LENGTH) {
            for (int length=5;length<=9;length+=4)
                if (!experiment((Test){g,VARIABLE,VARIABLE,length,MAX_PAIRS},timed)) return false;
        } else if (g==BURST) {
            for (int p=ONE;p<=SIXTEEN;p++)
                if (!experiment((Test){g,p,p,1<<(2*(p-ONE)),4096},timed)) return false;
        } else if (g==GRASS) {
            for (int count=64;count<=MAX_PAIRS;count*=4)
                if (!experiment((Test){g,PLAIN,BLADE,0,count},timed)) return false;
        } else {
            for (int p=FIXED;p<=VARIABLE;p++) for (int q=FIXED;q<=VARIABLE;q++)
                if (!experiment((Test){g,p,q,N,1},false)) return false;
        }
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
    journal=fopen(path,"w");
    snprintf(path,sizeof path,"%s/frames.bin",folder);
    raw=fopen(path,"wb");
    if (!journal || !raw) return false;
    u8 model=255;
    if (R_SUCCEEDED(cfguInit())) {
        CFGU_GetSystemModel(&model);
        cfguExit();
    }
    fprintf(journal,"lab,2.1,%s,%s,%u,%llu,%d,%d\n",LAB_ID,groups[profile],model,osGetTime(),WARM,SAMPLES);
    return sync_log();
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    int profile=REMAINING;
    FILE *request=fopen(ROOT "/once.txt","r");
    if (request) {
        int ok=fscanf(request,"%d",&profile);
        fclose(request);
        if (remove(ROOT "/once.txt") || ok!=1 || profile<0 || profile>=PROFILES) return 1;
    } else {
        while (running()) {
            u32 k=hidKeysDown();
            if (k&KEY_RIGHT) profile=(profile+1)%PROFILES;
            if (k&KEY_LEFT) profile=(profile+PROFILES-1)%PROFILES;
            printf("\x1b[HOpenSK Lab 2.1  %s\n\nLeft/Right: %-9s\n\n"
                   "check  images only, no switches\narea   2/8/32 px, full vs reuse\n"
                   "cache  repeated vs unique indices\nlength variable 3 vs 5/9\n"
                   "burst  1/4/16 triangles per point\ngrass  indexed vs point blades\n"
                   "switch GS edge across programs\nall    every group + timings\n"
                   "remaining length/burst/grass/switch\n\n"
                   "Experimental. Save work first.\nKeep SD inserted. START cancels.\n"
                   "A: run selected profile\n",LAB_ID,groups[profile]);
            if (k&KEY_A) break;
            gspWaitForVBlank();
        }
        if (stopped) { gfxExit(); return 0; }
    }
    printf("\x1b[2J\x1b[H");
    bool ready=open_run(profile) && init_gpu();
    printf("%s\n",folder);
    bool done=ready && run(profile);
    if (ready) {
        C3D_Fini();
        for (int p=0;p<PROGRAMS;p++) {
            shaderProgramFree(&program[p]);
            DVLB_Free(bin[p]);
        }
        linearFree(mesh);
        linearFree(pixels);
    }
    if (raw && fclose(raw)) done=false;
    const char *status=done?"complete":stopped?"cancelled":"error";
    if (journal) {
        fprintf(journal,"end,%s,%d,%d,%d,%d\n",status,tests,sequence,samples,different);
        if (fclose(journal)) status="write error";
    }
    printf("\x1b[5;1H\x1b[J%s: %d images, %d samples\nInvalid %d  Differences %d\nSTART: exit\n",
           status,sequence,samples,invalid,different);
    while (running()) gspWaitForVBlank();
    gfxExit();
    return !done || invalid;
}
