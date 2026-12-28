/* Lab 3: indexed vs point expansion, using the same ordered triangles. */
#include <3ds.h>
#include <citro3d.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <osk/pak.h>
#include <osk/mesh.h>
#include <osk/landscape.h>

#define ROOT "sdmc:/OpenSK-Lab3"
#define DATA "sdmc:/3ds/OpenSK/"
#define BIN(n) extern u8 _binary_##n##_shbin_start[],_binary_##n##_shbin_end[]
#define PROGRAM(n) {_binary_##n##_shbin_start,_binary_##n##_shbin_end}
BIN(indexed); BIN(cards); BIN(fan); BIN(strip); BIN(grid); BIN(plain);
BIN(packed); BIN(cardssolid); BIN(fansolid); BIN(stripsolid); BIN(gridsolid);
static const struct {u8 *start,*end;} binaries[]={
    PROGRAM(indexed),PROGRAM(cards),PROGRAM(fan),PROGRAM(strip),PROGRAM(grid),PROGRAM(plain),
    PROGRAM(packed),PROGRAM(cardssolid),PROGRAM(fansolid),PROGRAM(stripsolid),PROGRAM(gridsolid)
};
enum { ALL, GRASS, CANOPY, PARTICLES, RIBBON, TERRAIN, CHECK, OPAQUE, CUTOUT, PROFILES };
enum { N=128, PIXELS=N*N, BYTES=4*PIXELS, MAX_INST=512, WARM=3, SAMPLES=10,
       PLAIN=5, PACKED=6, PROGRAMS=sizeof binaries/sizeof binaries[0] };
static const char *names[]={"all","grass","canopy","particles","ribbon","terrain","check","opaque","cutout"};
static const int layout[]={0,1,2,1,3,4};
typedef struct { int nv,emit; u16 idx[24]; } Shape;
#include "shapes3.h"
typedef struct {float pos[4],uv[4];} Vertex;
typedef struct {
    struct { float xyz[3],rgba[4]; } vertices[16*MAX_INST];
    float uv[16*MAX_INST][2];
    float centers[MAX_INST][4];
    float packed[16*MAX_INST][4];
    u16 indices[24*MAX_INST],points[MAX_INST];
} Mesh;
static Mesh *mesh;
static Vertex local[16],grass[16];
static DVLB_s *bin[PROGRAMS];
static shaderProgram_s program[PROGRAMS];
static C3D_RenderTarget *rt;
static C3D_Tex tex;
static u32 *pixels,ref[PIXELS];
static FILE *journal,*raw,*trace;
static char folder[80];
static int sequence,failed,samples,tests,total;
static bool stopped,asset;
static u64 started;

/* Read just the selected records from the installed packs. */
static bool record(const char *file,u64 key,u16 type,u32 offset,void *dst,u32 size)
{
    FILE *f=fopen(file,"rb");
    if (!f) return false;
    OskPakHeader h;
    OskPakEntry e;
    bool ok=false;
    if (fread(&h,sizeof h,1,f)!=1 || h.magic!=OSK_PAK_MAGIC ||
        h.entry_count>1000000 || h.toc_offset>0x78000000) goto done;
    u32 lo=0,hi=h.entry_count;
    while (lo<hi) {
        u32 m=(lo+hi)/2;
        if (fseek(f,h.toc_offset+m*sizeof e,SEEK_SET) || fread(&e,sizeof e,1,f)!=1) break;
        if (e.key<key) lo=m+1;
        else if (e.key>key) hi=m;
        else {
            if (e.type==type && !e.flags && e.offset<0x78000000 && offset<0x4000000 &&
                offset<=e.size && size<=e.size-offset && !fseek(f,e.offset+offset,SEEK_SET))
                ok=fread(dst,size,1,f)==1;
            break;
        }
    }
done:
    fclose(f);
    return ok;
}

static float half(u16 h)
{
    int exp=(h>>10)&31;
    if (exp==31) return 0;
    return ldexpf((h&0x8000?-1.f:1.f)*((h&1023)+(exp?1024:0)),exp?exp-25:-24);
}

static Vertex vertex(float x,float y,float z,float u,float v,float light)
{
    return (Vertex){{roundf(x*16)/1024,roundf(y*16)/1024,roundf(z*256)/256,0},
                    {u,v,light,1}};
}

static bool load_grass(void)
{
    OskGrassHeader g;
    OskGrassType type;
    OskMeshHeader h;
    u64 key=osk_grass_table_key(60);
    if (!record(DATA "world_tamriel.osk",key,5,0,&g,sizeof g) || g.magic!=OSK_GRASS_MAGIC ||
        g.type_count<=17 || g.type_offset>0x100000 ||
        !record(DATA "world_tamriel.osk",key,5,g.type_offset+17*sizeof type,&type,sizeof type)) return false;
    key=type.mesh_key;
    if (!record(DATA "meshes.osk",key,1,0,&h,sizeof h) || h.magic!=OSK_MESH_MAGIC ||
        h.vertex_count!=16 || h.index_count!=24 || h.submesh_count!=1 ||
        (h.vertex_stride!=20 && h.vertex_stride!=24)) return false;
    u16 idx[24],data[16*12];
    if (!record(DATA "meshes.osk",key,1,h.index_offset,idx,sizeof idx) ||
        !record(DATA "meshes.osk",key,1,h.vertex_offset,data,16*h.vertex_stride)) return false;
    for (int i=0;i<16;i++) {
        static const int quad[]={0,1,2,2,3,0};
        for (int j=0;j<6;j++) if (idx[i/4*6+j]!=4*(i/4)+quad[j]) return false;
        const u16 *w=data+i*h.vertex_stride/2;
        float p[3];
        for (int k=0;k<3;k++) {
            p[k]=(s16)w[k]*h.pos_scale[k]+h.pos_bias[k];
            if (!isfinite(p[k]) || fabsf(p[k])>64) return false;
        }
        grass[i]=vertex((p[0]+.25f*p[1])*.18f,(p[2]-18+.25f*p[1])*.24f,p[1]/512,
                        half(w[6]),half(w[7]),.625f+.25f*(p[2]>18));
    }
    return true;
}

static void geometry(int kind,int count)
{
    const Shape *s=&shapes[layout[kind]-1];
    if (kind==GRASS && asset) memcpy(local,grass,sizeof local);
    else if (kind==GRASS || kind==PARTICLES) {
        for (int i=0;i<4;i++) {
            int x=i*3-5,y=kind==GRASS?-5:(i%2)*2-2;
            int w=kind==GRASS?2:3,h=kind==GRASS?8+(i%3):3;
            int bend=kind==GRASS?i-1:0;
            for (int j=0;j<4;j++) {
                int u=j==1 || j==2,v=j>=2;
                local[i*4+j]=vertex(x+w*u+v*bend,y+h*v,i/128.f,u,v,.625f+v*.25f);
            }
        }
    } else if (kind==CANOPY) {
        local[0]=vertex(0,0,.0625f,.5f,.5f,1);
        const int edge[8][2]={{6,0},{4,4},{0,6},{-4,3},{-6,0},{-4,-4},{0,-5},{4,-3}};
        for (int i=0;i<8;i++) {
            int x=edge[i][0],y=edge[i][1];
            local[i+1]=vertex(x,y,0,.5f+x/10.f,.5f+y/10.f,.5f+(i%2)*.25f);
        }
    } else if (kind==RIBBON) {
        const int cy[]={-2,0,2,1,-1};
        for (int i=0;i<10;i++)
            local[i]=vertex((i/2)*3-6,cy[i/2]+(i%2)*3-1,i/256.f,(i/2)*.25f,i%2,.875f);
    } else {
        for (int i=0;i<9;i++) {
            int x=i%3,y=i/3,h=i==4?2:i%2;
            local[i]=vertex(x*5-5,y*4-4+h,h/64.f,x*.5f,y*.5f,.5f+h*.25f);
        }
    }
    for (int i=0;i<count;i++) {
        int cell=(i*37)%64,layer=i/64;
        float *center=mesh->centers[i];
        center[0]=(cell%8*16-56+((layer*3+cell)%5-2))/64.f;
        center[1]=(cell/8*16-56+((layer*7+cell/8)%5-2))/64.f;
        center[2]=-.75f+layer/16.f;
        center[3]=1;
        mesh->points[i]=i;
        for (int j=0;j<s->nv;j++) {
            int n=i*s->nv+j;
            for (int k=0;k<3;k++) {
                mesh->vertices[n].xyz[k]=local[j].pos[k]+center[k];
                mesh->vertices[n].rgba[k]=local[j].uv[2];
            }
            mesh->vertices[n].rgba[3]=1;
            memcpy(mesh->packed[n],mesh->vertices[n].xyz,12);
            mesh->packed[n][3]=local[j].uv[2];
            memcpy(mesh->uv[n],local[j].uv,sizeof mesh->uv[n]);
        }
        for (int j=0;j<24;j++) mesh->indices[i*24+j]=i*s->nv+s->idx[j];
    }
    GSPGPU_FlushDataCache(mesh,sizeof *mesh);
}

static bool init_gpu(void)
{
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) return false;
    rt=C3D_RenderTargetCreate(N,N,GPU_RB_RGBA8,GPU_RB_DEPTH24_STENCIL8);
    pixels=linearAlloc(BYTES);
    mesh=linearAlloc(sizeof *mesh);
    if (!rt || !pixels || !mesh || !C3D_TexInit(&tex,16,16,GPU_RGBA8)) return false;
    GSPGPU_FlushDataCache(pixels,BYTES);
    static const int spread[]={0,1,4,5,16,17,20,21};
    for (int y=0;y<16;y++) for (int x=0;x<16;x++) {
        int n=(y/8*2+x/8)*64+spread[x%8]+2*spread[y%8];
        int dx=2*x-15,dy=2*y-15;
        ((u32*)tex.data)[n]=0x70cc4000u | (dx*dx+dy*dy<220?255:0);
    }
    C3D_TexSetFilter(&tex,GPU_NEAREST,GPU_NEAREST);
    C3D_TexSetWrap(&tex,GPU_REPEAT,GPU_REPEAT);
    C3D_TexFlush(&tex);
    for (int p=0;p<PROGRAMS;p++) {
        bool gs=(p>0 && p<PLAIN) || p>PACKED;
        bin[p]=DVLB_ParseFile((u32*)binaries[p].start,binaries[p].end-binaries[p].start);
        if (!bin[p] || bin[p]->numDVLE!=(gs?2:1) ||
            R_FAILED(shaderProgramInit(&program[p])) ||
            R_FAILED(shaderProgramSetVsh(&program[p],&bin[p]->DVLE[0]))) return false;
        if (gs && R_FAILED(shaderProgramSetGsh(&program[p],&bin[p]->DVLE[1],1))) return false;
    }
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    return true;
}

static void bind_scene(int kind,int variant,int cut)
{
    int p=variant?layout[kind]:0;
    C3D_BindProgram(&program[cut?p:PACKED+p]);
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    C3D_BufInfo *info=C3D_GetBufInfo();
    AttrInfo_Init(attrs);
    BufInfo_Init(info);
    AttrInfo_AddLoader(attrs,0,GPU_FLOAT,p || !cut?4:3);
    if (p) {
        BufInfo_Add(info,mesh->centers,16,1,0);
        C3D_BoolUnifSet(GPU_GEOMETRY_SHADER,0x68,variant==2);
        for (int j=0;j<shapes[p-1].nv;j++) {
            const float *v=local[j].pos,*u=local[j].uv;
            C3D_FVUnifSet(GPU_GEOMETRY_SHADER,2*j,v[0],v[1],v[2],0);
            C3D_FVUnifSet(GPU_GEOMETRY_SHADER,2*j+1,u[0],u[1],u[2],1);
        }
    } else if (!cut) {
        BufInfo_Add(info,mesh->packed,16,1,0);
    } else {
        AttrInfo_AddLoader(attrs,1,GPU_FLOAT,4);
        AttrInfo_AddLoader(attrs,2,GPU_FLOAT,2);
        BufInfo_Add(info,mesh->vertices,sizeof mesh->vertices[0],2,0x10);
        BufInfo_Add(info,mesh->uv,sizeof mesh->uv[0],1,2);
    }
    if (cut) C3D_TexBind(0,&tex);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,cut?GPU_TEXTURE0:GPU_PRIMARY_COLOR,0);
    C3D_TexEnvFunc(env,C3D_Both,cut?GPU_MODULATE:GPU_REPLACE);
    C3D_DirtyTexEnv(env);
    C3D_AlphaTest(cut,GPU_GREATER,127);
}

static bool running(void)
{
    if (!aptMainLoop()) stopped=true;
    hidScanInput();
    if (hidKeysDown()&KEY_START) stopped=true;
    return !stopped;
}

static int stage,block_id=-1;

static bool mark(const char *phase)
{
    printf("\x1b[12;1HProbe %d  %-24s",stage,phase);
    fflush(stdout);
    fprintf(trace,"%llu,%d,%d,%d,%d,%s\n",osGetTime()-started,stage,tests,sequence,block_id,phase);
    return fflush(trace)==0 && !ferror(trace);
}

/* Never free buffers still owned by an outstanding GPU submission.
 * If the queue recovers after the warning, abort rather than measuring it. */
static bool wait_frame(const char *phase)
{
    u64 start=svcGetSystemTick();
    bool late=false;
    while (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) {
        u64 ticks=svcGetSystemTick()-start;
        if (ticks>3ULL*SYSCLOCK_ARM11 && !late) {
            late=true;
            mark(phase);
            printf("\x1b[14;1HGPU timeout. Waiting for idle.\nDo not remove SD.");
            fflush(stdout);
        }
        if (late) svcSleepThread(10000000);
        else if (ticks>SYSCLOCK_ARM11/50) svcSleepThread(1000000);
    }
    if (late) {
        C3D_FrameEnd(0);
        mark("queue recovered; abort");
        return false;
    }
    return true;
}

static bool draw(int count,int variant,bool capture)
{
    if (!running() || !wait_frame("timeout before draw")) return false;
    C3D_RenderTargetClear(rt,C3D_CLEAR_ALL,0,0);
    C3D_FrameDrawOn(rt);
    if (variant) C3D_DrawElements(GPU_GEOMETRY_PRIM,count,C3D_UNSIGNED_SHORT,mesh->points);
    else C3D_DrawElements(GPU_TRIANGLES,count?count*24:3,C3D_UNSIGNED_SHORT,mesh->indices);
    if (capture) mark("submit draw");
    C3D_FrameEnd(0);
    return true;
}

static bool read_pixels(void)
{
    if (!wait_frame("timeout draw")) return false;
    mark("submit transfer");
    /* Inside a frame this enqueues the transfer instead of waiting for
     * PPF unconditionally. Keep the two queue waits distinguishable. */
    C3D_SyncDisplayTransfer(rt->frameBuf.colorBuf,GX_BUFFER_DIM(N,N),pixels,
        GX_BUFFER_DIM(N,N),GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
        GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8));
    C3D_FrameEnd(0);
    if (!wait_frame("timeout transfer")) return false;
    C3D_FrameEnd(0);
    GSPGPU_InvalidateDataCache(pixels,BYTES);
    return mark("readback complete");
}

static bool preflight(bool textured)
{
    for (stage=textured?5:1;stage<=(textured?5:4);stage++) {
        if (!mark("prepare")) return false;
        if (stage==1) {
            /* Lab 2's one-attribute VS; no texture or depth test. */
            C3D_BindProgram(&program[PLAIN]);
            C3D_AttrInfo *attrs=C3D_GetAttrInfo();
            AttrInfo_Init(attrs);
            AttrInfo_AddLoader(attrs,0,GPU_FLOAT,4);
            C3D_BufInfo *info=C3D_GetBufInfo();
            BufInfo_Init(info);
            BufInfo_Add(info,mesh->centers,16,1,0);
            C3D_TexEnv *env=C3D_GetTexEnv(0);
            C3D_TexEnvInit(env);
            C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
            C3D_DirtyTexEnv(env);
        } else {
            if (stage>=4) geometry(GRASS,1);
            bind_scene(GRASS,0,stage==5);
        }
        if (stage<=3) {
            static const float pos[3][4]={{-.5f,-.5f,-.5f,1},{.5f,-.5f,-.5f,1},{0,.5f,-.5f,1}};
            memcpy(mesh->centers,pos,sizeof pos);
            for (int i=0;i<3;i++) {
                mesh->indices[i]=i;
                memcpy(mesh->vertices[i].xyz,pos[i],12);
                memcpy(mesh->packed[i],pos[i],16);
                for (int k=0;k<4;k++) mesh->vertices[i].rgba[k]=1;
                mesh->uv[i][0]=mesh->uv[i][1]=.5f;
            }
            GSPGPU_FlushDataCache(mesh,sizeof *mesh);
        }
        C3D_DepthTest(stage>=3,GPU_GREATER,stage>=3?GPU_WRITE_ALL:GPU_WRITE_COLOR);
        if (!mark("begin frame") || !draw(stage>=4,0,true) || !read_pixels()) return false;
        int covered=0;
        for (int i=0;i<PIXELS;i++) covered+=(pixels[i]&255)!=0;
        fprintf(trace,"coverage,%d,%d\n",stage,covered);
        if (!covered || (stage<=3 && (covered<1900 || covered>2200))) {
            mark("bad coverage");
            return false;
        }
        if (!mark("passed")) return false;
    }
    stage=0;
    return true;
}

static bool sync_log(void) { return fflush(journal)==0 && !ferror(journal); }

static bool experiment(int kind,int count,int cut,bool timed)
{
    static const int order[]={0,1,2,2,1,0};
    const Shape *s=&shapes[layout[kind]-1];
    fprintf(journal,"test,%d,%s,%d,%d,%d,%d\n",tests++,names[kind],count,cut,s->nv,s->emit);
    geometry(kind,count);
    bool valid=true;
    for (int step=0;step<(timed?9:3);step++) {
        int v=step<3?step:order[step-3];
        printf("\x1b[5;1HTest %02d/%02d  %3d%%   %lus    \n%-10s %d  %-8s    \n"
               "%-6s %d   %-9s    \nImages %d  Samples %d     \nSTART: cancel between draws\n",
               tests,total,(tests-1)*100/total,(u32)((osGetTime()-started)/1000),
               names[kind],count,cut?"cutout":"opaque",step<3?"image":"block",
               step<3?step+1:step-2,v==0?"indexed":v==1?"full":"reuse",sequence,samples);
        fflush(stdout);
        fprintf(journal,"%s,%d,%d\n",step<3?"begin":"block",step<3?sequence:step-3,v);
        if (!sync_log()) return false;
        block_id=step;
        if (!mark("bind")) return false;
        bind_scene(kind,v,cut);
        if (step<3) {
            if (!mark("begin frame") || !draw(count,v,true) || !read_pixels()) return false;
            u32 checksum=2166136261u;
            int covered=0,delta=0;
            for (int i=0;i<PIXELS;i++) {
                checksum=(checksum^pixels[i])*16777619u;
                covered+=(pixels[i]&255)!=0;
                if (!v) ref[i]=pixels[i];
                delta+=ref[i]!=pixels[i];
            }
            if (covered<64 || delta) valid=false;
            if (!mark("write image") || fwrite(pixels,BYTES,1,raw)!=1 || fflush(raw)) return false;
            fprintf(journal,"image,%d,%d,%d,%08lx\n",sequence++,covered,delta,checksum);
            if (step==2 && !valid) {
                failed++;
                fprintf(journal,"skip,%d\n",tests-1);
                break;
            }
        } else {
            float cpu[SAMPLES],gpu[SAMPLES],usage[SAMPLES];
            for (int i=-WARM;i<SAMPLES;i++) {
                if (!draw(count,v,false) || !wait_frame("timeout benchmark")) return false;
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
        }
    }
    return sync_log();
}

static bool run(int profile)
{
    total=profile==ALL || profile==CHECK?20:profile>=OPAQUE?10:4;
    started=osGetTime();
    if (!preflight(false)) return false;
    for (int cut=0;cut<=1;cut++) {
        if ((profile==OPAQUE && cut) || (profile==CUTOUT && !cut)) continue;
        if (cut && !preflight(true)) return false;
        for (int kind=GRASS;kind<=TERRAIN;kind++) {
            if (profile>=GRASS && profile<=TERRAIN && profile!=kind) continue;
            for (int count=64;count<=MAX_INST;count*=8)
                if (!experiment(kind,count,cut,profile!=CHECK)) return false;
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
    snprintf(path,sizeof path,"%s/steps.csv",folder);
    trace=fopen(path,"w");
    if (!journal || !raw || !trace) return false;
    u8 model=255;
    if (R_SUCCEEDED(cfguInit())) {
        CFGU_GetSystemModel(&model);
        cfguExit();
    }
    fprintf(journal,"lab,3.2,%s,%s,%u,%llu,%s\n",LAB_ID,names[profile],model,osGetTime(),asset?"OSKG17":"synthetic");
    return sync_log();
}

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    int profile=OPAQUE;
    asset=load_grass();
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
            printf("\x1b[HOpenSK Lab 3.2  %s\nGrass: %s\n\nLeft/Right: %-10s\n\n"
                   "Indexed / full GS / reuse GS\n64 and 512 instances\nStart with opaque (no UV).\n"
                   "Check: images only\n\nExperimental. Save work first.\nKeep SD inserted.\n"
                   "A: run    START: exit\n",LAB_ID,asset?"OSKG17":"synthetic",names[profile]);
            if (k&KEY_A) break;
            gspWaitForVBlank();
        }
        if (stopped) { gfxExit(); return 0; }
    }
    printf("\x1b[2J\x1b[H");
    bool ready=open_run(profile) && init_gpu();
    printf("%s\nGrass: %s\n",folder,asset?"OSKG17":"synthetic");
    bool done=ready && run(profile);
    if (ready) {
        C3D_Fini();
        for (int p=0;p<PROGRAMS;p++) {
            shaderProgramFree(&program[p]);
            DVLB_Free(bin[p]);
        }
        C3D_TexDelete(&tex);
        linearFree(mesh);
        linearFree(pixels);
    }
    if (trace && fclose(trace)) done=false;
    if (raw && fclose(raw)) done=false;
    const char *status=done?"complete":stopped?"cancelled":"error";
    if (journal) {
        fprintf(journal,"end,%s,%d,%d,%d,%d\n",status,tests,sequence,samples,failed);
        if (fclose(journal)) status="write error";
    }
    printf("\x1b[5;1H\x1b[J%s: %d images, %d samples\nSkipped %d\nSTART: exit\n",
           status,sequence,samples,failed);
    while (running()) gspWaitForVBlank();
    gfxExit();
    return !done || failed;
}
