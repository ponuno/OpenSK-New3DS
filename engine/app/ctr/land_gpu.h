#include <citro3d.h>
#include <osk/world.h>
#include <osk/mesh.h>
#include "light95.h"

// Test 93: live wide-top request (default off). Defined before play.h includes
// this header so settings can flip it at run time; see wide93.h.
bool wide93_requested=false;

extern u8 _binary_surface_shbin_start[],_binary_surface_shbin_end[];
extern u8 _binary_plants138_shbin_start[],_binary_plants138_shbin_end[];
static DVLB_s *plantBin138;
static shaderProgram_s plantShader138;
enum { LAND_QUADS=100, LAND_NV=17*17, LAND_NI=16*16*6 };
#include "gfx/ctr/river.h"
#include "gfx/ctr/coarse.h"
// Four-cell fans share a single edge internally. Each external edge keeps
// all four segments, matching both the 17x17 grid and Test 37's coarse grid.
static u16 *distant;
static unsigned distant_count,distant_draws;
static void build_distant(void) {
    const int stride[4]={1,17,-1,-17};
    for (int y=0;y<16;y+=4) for (int x=0;x<16;x+=4) {
        int a=y*17+x,center=a+36;
        const bool boundary[4]={y==0,x==12,y==12,x==0};
        for (int side=0;side<4;side++) {
            int segments=boundary[side]?4:1,step=stride[side]*(4/segments);
            for (int j=0;j<segments;j++) {
                distant[distant_count++]=center;
                distant[distant_count++]=a;
                a+=step;
                distant[distant_count++]=a;
            }
        }
    }
    GSPGPU_FlushDataCache(distant,distant_count*sizeof(u16));
}
#include "residents.h"
typedef struct { float xyz[3]; u8 rgba[4]; } WorldVertex96;
_Static_assert(sizeof(WorldVertex96)==16,"PICA world stride");
enum { MODEL_NV=120000, KEEP_NV=10000, MODEL_NI=450000, OUTDOOR_PARTS=384, MODEL_PARTS=640 };
enum { CAP=155000 };
#include "lod_bridge.h"
_Static_assert(MODEL_NV+KEEP_NV<=CAP && MODEL_PARTS<1024,"model cache capacity");
#include "map_mesh93.h"
typedef struct {
    WorldVertex96 v[CAP];
    union { u16 indices[2][MODEL_NI]; MapMesh93 paused_map; };
    u8 uv[];
} ModelFrame;
static unsigned stride169,parts169,wide169,switches169;
enum { POOL170=512*1024 };
static u8 *pool170;
_Static_assert(sizeof(MapMesh93)<=2*MODEL_NI*sizeof(u16),"map exceeds paused index storage");
static unsigned bank,wrap_waits,prepared;
static bool acquired;
static void acquire_frame(void);
static void dialogue93_before_frame_end(void);
static u64 wait_ticks;
static u64 submit_ticks;
/* One sample, published only after both jobs have joined. The collector
   owns scan/rank; only the main thread touches wait_ticks and the rest. */
enum { SCAN144,RANK144,JOIN144,SELECT144,SORT144,CACHE144,VERT144,
       INDEX144,FLUSH144,STATIC144,SKINWAIT144,DYNAMIC144,END144,QUEUE144,
       LOOKUP144,COUNT144 };
static u64 ticks144[COUNT144];
static unsigned batches144;
static bool level_probe95;
static struct { u64 app,render,model,npc; float gpu; unsigned n; } profile;
/* The model worker never calls Citro3D. It may append fresh vertices and
   fill the inactive index bank; recycling active vertices needs this fence. */
static struct {
    LightEvent fence;
    bool active,needsFence;
    const OskAppFrame *frame;
    unsigned count,selected,indices,dirty,first,last,writeStart;
    float ty;
    u64 blocked,start,finish;
} job149;
static struct {
    unsigned jobs,fences;
    u64 elapsed,blocked,join,overlap;
} stat149;
static void model_fence149(void) {
    if (!job149.active) { acquire_frame(); return; }
    if (!job149.needsFence) return;
    u64 start=svcGetSystemTick();
    LightEvent_Wait(&job149.fence);
    job149.blocked+=svcGetSystemTick()-start;
    job149.needsFence=false;
}
static inline u64 model_stamp149(void) {
    return sample144?svcGetSystemTick()-(job149.active?job149.blocked:wait_ticks):0;
}
static inline void model_split149(unsigned phase,u64 *start) {
    if (sample144) {
        u64 end=model_stamp149();
        ticks144[phase]+=end-*start;
        *start=end;
    }
}
static inline u64 stamp144(void) {
    return sample144?svcGetSystemTick()-wait_ticks:0;
}
static inline void split144(unsigned phase,u64 *start) {
    if (sample144) {
        u64 end=stamp144();
        ticks144[phase]+=end-*start;
        *start=end;
    }
}
static float gpu_previous_ms;
enum { MAX_MAPS=9215, MAP_HASH=16384 };
#include "decal142.h"
_Static_assert(MAX_MAPS*512+511<DECAL142,"decal flag overlaps map id");
static unsigned decalDraws142,dirtDraws142,wallDraws142;
static unsigned exterior143,snow143,rope143;
static struct { u64 key; C3D_Tex tex; u32 offset,stamp,stream; u16 w,h; bool rgb,packed; } maps[MAX_MAPS+1];
static bool adaptive110;
static unsigned etc110,alpha110,raw110;
static unsigned map_count;
_Static_assert(MAX_MAPS<=65535,"map handle exceeds hash entry");
static u16 map_hash[MAP_HASH];
/* Palette and mip decoding are synchronous on the render thread. */
static u16 map_scratch96[128*128];
#include <errno.h>
#include "platform/file.h"
static OskFile map_file={.fd=-1};
static bool baked_ready;
static const char *init_step="Citro3D";
static bool use_mips=true;
static unsigned epoch,reads,resident_bytes,uploads,evictions,read_errors;
#include "mip96.h"
static unsigned compact96,alloc_fail96;
static unsigned map_size96(const C3D_Tex *tex) {
    return C3D_TexCalcTotalSize(tex->size,tex->maxLevel);
}
static unsigned map_budget110(void) { return (adaptive110?4u:5u)<<20; }
static u32 hash110(u32 hash,const u8 *p,unsigned n) {
    while (n--) hash=(hash^*p++)*16777619u;
    return hash;
}
/* Keep the original index offsets for FX95 identity. Validate every range
 * before switching away from maps58.bin. No allocations during streaming. */
static bool maps110_open(const u8 *index,unsigned size) {
    if (gpu_probe107 || osk_file_open(&map_file,"sdmc:/3ds/OpenSK/maps110.bin")!=OSK_OK) return false;
    u32 header[4],bytes=(map_count-1)*4;
    u32 *table=malloc(bytes);
    bool ok=table && osk_file_read_at(&map_file,0,header,16)==16 &&
        !memcmp(header,"MAPS110A",8) && header[2]==map_count-1 &&
        osk_file_read_at(&map_file,16,table,bytes)==bytes &&
        header[3]==hash110(hash110(2166136261u,index,size),(const u8*)table,bytes);
    unsigned end=16+bytes,packed=0;
    for (unsigned i=1;ok && i<map_count;i++) {
        const typeof(*maps) *m=maps+i;
        bool compressed=table[i-1]>>31;
        ok=(table[i-1]&0x7fffffffu)==end;
        unsigned pixels=m->w*m->h;
        end+=!compressed?2*pixels:!m->rgb?pixels:
            C3D_TexCalcTotalSize(pixels/2,C3D_TexCalcMaxLevel(m->w,m->h));
        packed+=compressed;
    }
    if (ok && end==map_file.size && packed) {
        for (unsigned i=1;i<map_count;i++) {
            maps[i].stream=table[i-1]&0x7fffffffu;
            maps[i].packed=table[i-1]>>31;
        }
        OSK_LOGI("CTR110 maps %u compressed of %u bytes %u",packed,map_count-1,end);
    } else {
        OSK_LOGW("CTR110 invalid maps110.bin, using maps58.bin");
        osk_file_close(&map_file);
        ok=false;
    }
    free(table);
    return ok;
}
// PICA200 16-bit textures are 8x8 texel Morton tiles. A 2x2 source block
// inside one tile is four consecutive halfwords.
static void filter565(C3D_Tex *t) {
    static const u8 spread[8]={0,1,4,5,16,17,20,21};
    for (int l=1;l<=t->maxLevel;l++) {
        int w=t->width>>l,h=t->height>>l;
        const u16 *src=C3D_Tex2DGetImagePtr(t,l-1,NULL);
        u16 *dst=C3D_Tex2DGetImagePtr(t,l,NULL);
        for (int ty=0;ty<h/8;ty++) for (int tx=0;tx<w/8;tx++) {
            u16 *tile=dst+(ty*(w/8)+tx)*64;
            for (int ly=0;ly<8;ly++) for (int lx=0;lx<8;lx++) {
                int sx=lx*2,sy=ly*2;
                int stx=tx*2+(sx>>3),sty=ty*2+(sy>>3);
                const u16 *q=src+(sty*(w/4)+stx)*64+spread[sx&7]+2*spread[sy&7];
                unsigned rb=0,g=0;
                for (int j=0;j<4;j++) { rb+=q[j]&0xf81f; g+=q[j]&0x7e0; }
                tile[spread[lx]+2*spread[ly]]=(((rb+0x1002)>>2)&0xf81f)|(((g+0x40)>>2)&0x7e0);
            }
        }
    }
    C3D_TexSetFilterMipmap(t,GPU_LINEAR);
    C3D_TexSetLodBias(t,.25f);
}
static unsigned diffuse_slot(u64 key) {
    unsigned i=key&(MAP_HASH-1);
    while (map_hash[i] && maps[map_hash[i]].key!=key) i=(i+1)&(MAP_HASH-1);
    return i;
}
// The engine chooses exact weather/phase keys. Return stable indices, never
// transient GPU pointers: the renderer pins only layers actually used.
OskGpuTexture ctr_sky_map(u64 key) {
    return key ? map_hash[diffuse_slot(key)] : 0;
}
static u64 sky_map_key(OskGpuTexture handle) {
    return handle && handle<map_count ? maps[handle].key : 0;
}
// During CPU preparation the preceding frame can still reference textures.
static unsigned map_read_limit=10;
static u32 loaded121[MAX_MAPS/32+1]; /* one-based ids, including MAX_MAPS */
static unsigned inspected121;
static unsigned victim121(bool fenced) {
    unsigned old=0;
    for (unsigned w=0;w<MAX_MAPS/32+1;w++) {
        u32 bits=loaded121[w];
        while (bits) {
            unsigned j=32*w+__builtin_ctz(bits);
            bits&=bits-1;
            inspected121++;
            if (maps[j].stamp!=epoch && (fenced || maps[j].stamp!=epoch-1) &&
                (!old || maps[j].stamp<maps[old].stamp)) old=j;
        }
    }
    return old;
}
static bool evict_map96(void) {
    unsigned old=residency121?victim121(acquired):0;
    if (!residency121) for (unsigned j=1;j<map_count;j++)
        if (maps[j].tex.data && maps[j].stamp!=epoch && (acquired || maps[j].stamp!=epoch-1) &&
            (!old || maps[j].stamp<maps[old].stamp)) old=j;
    if (!old) return false;
    loaded121[old>>5]&=~(1u<<(old&31));
    resident_bytes-=map_size96(&maps[old].tex);
    C3D_TexDelete(&maps[old].tex);
    maps[old].tex=(C3D_Tex){0};
    evictions++;
    return true;
}
#include "maps158.h"
static unsigned warm157,used157,bytes157;
static u8 pending157[MAX_MAPS+1];
static u64 readTicks157;
static unsigned lookup_map_mode117(u64 key,bool speculative) {
    unsigned id=map_hash[diffuse_slot(key)];
    if (!id) return 0;
    typeof(*maps) *m=maps+id;
    m->stamp=epoch;
    if (m->tex.data) {
        if (!speculative && pending157[id]) { pending157[id]=0; used157++; }
        return id;
    }
    pending157[id]=0;
    if (reads>=map_read_limit) return 0;
    unsigned bytes=2*m->w*m->h;
    unsigned w=m->w,h=m->h;
    if (!m->packed && w>=64 && h>=64 && linearSpaceFree()<2u*1024*1024) { w/=2; h/=2; }
    unsigned base=m->packed?(m->rgb?w*h/2:w*h):2*w*h;
    unsigned size=m->rgb&&use_mips?C3D_TexCalcTotalSize(base,C3D_TexCalcMaxLevel(w,h)):base;
    while (resident_bytes+size>map_budget110())
        if (speculative || !evict_map96()) return 0;
    reads++;
    C3D_Tex t={0};
    unsigned retries=0;
    GPU_TEXCOLOR fmt=m->packed?(m->rgb?GPU_ETC1:GPU_ETC1A4):(m->rgb?GPU_RGB565:GPU_RGBA4);
    while (!(m->rgb&&use_mips?C3D_TexInitMipmap(&t,w,h,fmt):C3D_TexInit(&t,w,h,fmt))) {
        if (speculative) return 0;
        /* World streaming can exhaust linear memory below the cache cap.
         * Reclaim stale textures before dropping a visible actor's material. */
        if (retries++<2 && evict_map96()) continue;
        if (m->packed || w<32 || h<32) { alloc_fail96++; return 0; }
        w/=2; h/=2;
    }
    u16 *raw96=map_scratch96;
    if (m->packed) bytes=size;
    if ((m->packed && map_size96(&t)!=size) ||
        !read158(id,w==m->w?t.data:raw96,bytes)) {
        C3D_TexDelete(&t); read_errors++; return 0;
    }
    if (w!=m->w) {
        for (unsigned x=m->w,y=m->h;x>w;x/=2,y/=2)
            map_half96(x==2*w?t.data:raw96,raw96,x,y,m->rgb);
        compact96++;
    }
    if (m->packed) {
        if (m->rgb) {
            C3D_TexSetFilterMipmap(&t,GPU_LINEAR);
            C3D_TexSetLodBias(&t,.25f);
            etc110++;
        } else alpha110++;
    } else {
        raw110++;
        if (m->rgb&&use_mips) filter565(&t);
    }
    C3D_TexSetFilter(&t,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(&t,GPU_REPEAT,GPU_REPEAT);
    C3D_TexFlush(&t);
    m->tex=t;
    loaded121[id>>5]|=1u<<(id&31);
    resident_bytes+=map_size96(&t);
    uploads++;
    return id;
}
static unsigned lookup_map(u64 key) { return lookup_map_mode117(key,false); }
// Riverwood fixture: five columns, six rows, four quadrants per cell.
enum { BAKED_LIMIT=48 };
static C3D_Tex baked[BAKED_LIMIT];
static unsigned baked_offset[120],baked_stamp[BAKED_LIMIT],baked_key[BAKED_LIMIT];
static FILE *baked_file;
/* Keep the original tiled RGB565 bytes in ordinary RAM. GPU slots and
   filtering stay identical; the ETC fixture has a separate file layout. */
enum { RAW155=32768, FILE155=4+120*(8+RAW155) };
static u8 *land155;
/* Separate RAM positions from immutable file offsets. On heap pressure keep
   the most recently used tiles that don't already have a GPU copy. */
static unsigned pos178[120],last178[120],slots178;
/* Spare CPU copies in linear memory, never referenced by GPU commands.
   Keep the main heap and graphics allocations independent. */
static u8 *spare181[120];
static unsigned count181,hits181,drops181;
static void release181(unsigned reserve) {
    while (count181 && (!reserve || linearSpaceFree()<reserve)) {
        int cold=-1;
        for (int i=0;i<120;i++)
            if (spare181[i] && (cold<0 || last178[i]<last178[cold])) cold=i;
        linearFree(spare181[cold]);
        spare181[cold]=NULL;
        count181--;
        drops181++;
    }
}
static bool save181(unsigned key,const u8 *data) {
    if (spare181[key]) return true;
    if (linearSpaceFree()<3u*1024*1024+RAW155) return false;
    u8 *copy=linearAlloc(RAW155);
    if (!copy) return false;
    memcpy(copy,data,RAW155);
    spare181[key]=copy;
    count181++;
    return true;
}
static bool on_gpu181(unsigned key) {
    for (unsigned i=0;i<BAKED_LIMIT;i++) if (baked_key[i]==key+1) return true;
    return false;
}
static void trim178(unsigned keep) {
    if (!land155 || keep>=slots178) return;
    if (!keep) {
        for (unsigned i=0;i<120;i++)
            if (pos178[i] && !on_gpu181(i)) save181(i,land155+pos178[i]);
        memset(pos178,0,sizeof pos178);
        free(land155);
        land155=NULL;
        slots178=0;
        return;
    }
    unsigned rank[120];
    for (unsigned i=0;i<120;i++) rank[i]=last178[i]?last178[i]:1;
    for (unsigned i=0;i<BAKED_LIMIT;i++)
        if (baked_key[i] && baked_key[i]<=120) rank[baked_key[i]-1]=0;
    for (unsigned n=slots178;n>keep;n--) {
        int cold=-1;
        for (int i=0;i<120;i++) if (pos178[i] && (cold<0 || rank[i]<rank[cold])) cold=i;
        if (!on_gpu181(cold)) save181(cold,land155+pos178[cold]);
        pos178[cold]=0;
    }
    unsigned limit=4+keep*(8+RAW155);
    bool used[120]={0};
    for (int i=0;i<120;i++) if (pos178[i]) used[(pos178[i]-12)/(8+RAW155)]=true;
    unsigned next=0;
    for (int i=0;i<120;i++) if (pos178[i]>limit) {
        while (used[next]) next++;
        unsigned off=12+(next++)*(8+RAW155);
        memcpy(land155+off,land155+pos178[i],RAW155);
        pos178[i]=off;
    }
    u8 *smaller=realloc(land155,limit);
    if (!smaller) { trim178(0); return; }
    land155=smaller;
    slots178=keep;
}
/* A GPU victim still contains the original RGB565 base level. Retain it
   in the incoming tile's slot, or replace a cold copy on a disk miss. */
static void swap181(u8 *dst,u8 *copy) {
    u8 tmp[512];
    for (unsigned j=0;j<RAW155;j+=sizeof tmp) {
        memcpy(tmp,dst+j,sizeof tmp);
        memcpy(dst+j,copy+j,sizeof tmp);
        memcpy(copy+j,tmp,sizeof tmp);
    }
}
static bool fetch178(unsigned key,unsigned old,u8 *dst) {
    last178[key]=epoch+1;
    unsigned off=pos178[key];
    bool victim=old && old<=120 && !pos178[old-1];
    if (spare181[key]) {
        u8 *copy=spare181[key];
        spare181[key]=NULL;
        if (victim) {
            swap181(dst,copy);
            spare181[old-1]=copy;
        } else {
            memcpy(dst,copy,RAW155);
            linearFree(copy);
            count181--;
        }
        hits181++;
        return true;
    }
    if (victim) {
        if (off) {
            swap181(dst,land155+off);
            pos178[key]=0;
        } else {
            if (save181(old-1,dst) || !slots178) return false;
            int cold=-1;
            for (int i=0;i<120;i++) if (pos178[i] && (cold<0 || last178[i]<last178[cold])) cold=i;
            off=pos178[cold];
            pos178[cold]=0;
            memcpy(land155+off,dst,RAW155);
            pos178[old-1]=off;
            return false;
        }
        pos178[old-1]=off;
    } else if (off) memcpy(dst,land155+off,RAW155);
    return off!=0;
}
static struct {
    u64 exterior,terrain,seams,actors,output,sd;
    unsigned ram,reads;
} cost155;
static bool preload155(FILE *fp) {
    extern u32 __ctru_heap_size;
    if (__ctru_heap_size<77u*1024*1024 || fseek(fp,0,SEEK_SET)) return false;
    u8 *data=malloc(FILE155);
    if (!data) return false;
    if (fread(data,1,FILE155,fp)!=FILE155) { free(data); return false; }
    land155=data;
    memcpy(pos178,baked_offset,sizeof pos178);
    memset(last178,0,sizeof last178);
    slots178=120;
    return true;
}
static FILE *etc_file109;
enum { CHAIN109=10912, HEADER109=8+64*8 };
static u64 layers109[64];
static bool open_etc109(void) {
    char magic[8];
    etc_file109=fopen("sdmc:/land109.etc","rb");
    if (!etc_file109 || fread(magic,1,8,etc_file109)!=8 || memcmp(magic,"ETC1M109",8) ||
        fread(layers109,sizeof layers109,1,etc_file109)!=1) return false;
    unsigned n=0;
    while (n<64 && layers109[n]) n++;
    return n && !fseek(etc_file109,0,SEEK_END) && ftell(etc_file109)==HEADER109+(120+n)*CHAIN109;
}
static void reset_baked109(void) {
    /* Called only after FrameBegin retires the last user of this cache. */
    for (unsigned i=0;i<BAKED_LIMIT;i++) {
        if (baked[i].data) C3D_TexDelete(baked+i);
        baked[i]=(C3D_Tex){0};
        baked_stamp[i]=baked_key[i]=0;
    }
}
static int land_slot(int x,int y,unsigned q) {
    if (x<3 || x>7 || y< -14 || y> -9 || q>=4) return -1;
    return ((y+14)*5+x-3)*4+q;
}
static bool load_baked(void) {
    FILE *fp=fopen("sdmc:/3ds/OpenSK/land55.bin","rb");
    if (!fp) { OSK_LOGI("CTR91 land55 open errno %d",errno); return false; }
    u32 count;
    bool ok=fread(&count,4,1,fp)==1 && count==120;
    for (unsigned i=0;ok && i<count;i++) {
        s16 xy[2]; u32 q;
        if (fread(xy,2,2,fp)!=2 || fread(&q,4,1,fp)!=1) { ok=false; break; }
        int slot=land_slot(xy[0],xy[1],q);
        if (slot<0 || baked_offset[slot]) { ok=false; break; }
        baked_offset[slot]=4+i*(32768+8)+8;
        ok=fseek(fp,32768,SEEK_CUR)==0;
    }
    if (!ok) OSK_LOGI("CTR91 land55 invalid at %ld errno %d",ftell(fp),errno);
    if (ok) {
        u64 start=svcGetSystemTick();
        bool loaded=preload155(fp);
        OSK_LOGI("CTR155 land55 RAM %u load_ms %u",loaded?FILE155:0,
                 (unsigned)((svcGetSystemTick()-start)*1000/SYSCLOCK_ARM11));
    }
    fclose(fp);
    return ok;
}
/* Called after FrameBegin has retired the previous frame. Never recycle
   a texture already referenced by this command list. */
static int baked_texture96(int key) {
    if (key<0) return -1;
    int victim=-1;
    for (int i=0;i<BAKED_LIMIT;i++) {
        if (baked_key[i]==(unsigned)key+1) {
            if (key<120) last178[key]=epoch+1;
            baked_stamp[i]=epoch;
            return i;
        }
        if (baked_stamp[i]!=epoch && (victim<0 || baked_stamp[i]<baked_stamp[victim])) victim=i;
    }
    if (victim<0) return -1;
    C3D_Tex *t=baked+victim;
    bool etc=(flags109&ETC109)!=0;
    if (key>=120 && !etc) return -1;
    if (!t->data && !C3D_TexInitMipmap(t,128,128,etc?GPU_ETC1:GPU_RGB565)) return -1;
    unsigned old=baked_key[victim];
    baked_key[victim]=0;
    if (etc) t->maxLevel=C3D_TexCalcMaxLevel(128,128);
    if (!etc && fetch178(key,old,t->data)) {
        cost155.ram++;
    } else {
        u64 start=svcGetSystemTick();
        if (!etc && !baked_file) baked_file=fopen("sdmc:/3ds/OpenSK/land55.bin","rb");
        FILE *source=etc?etc_file109:baked_file;
        bool ok=source && (!etc || map_size96(t)==CHAIN109) &&
            !fseek(source,etc?HEADER109+key*CHAIN109:baked_offset[key],SEEK_SET) &&
            fread(t->data,etc?CHAIN109:RAW155,1,source)==1;
        cost155.sd+=svcGetSystemTick()-start;
        cost155.reads++;
        if (!ok) { read_errors++; return -1; }
    }
    if (etc) {
        C3D_TexSetFilterMipmap(t,GPU_LINEAR);
        C3D_TexSetLodBias(t,.25f);
    } else filter565(t);
    C3D_TexSetFilter(t,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(t,GPU_REPEAT,GPU_REPEAT);
    C3D_TexFlush(t);
    baked_key[victim]=key+1;
    baked_stamp[victim]=epoch;
    return victim;
}
static bool load_maps(void) {
    init_step="maps58.idx open";
    OskFile file;
    if (osk_file_open(&file,"sdmc:/3ds/OpenSK/maps58.idx")!=OSK_OK) return false;
    // Packed <QIHHI records have a 20-byte stride, not the native ARM alignment.
    init_step="maps58.idx size";
    if (file.size<24 || file.size>4+MAX_MAPS*20) { osk_file_close(&file); return false; }
    unsigned size=file.size;
    init_step="maps58.idx buffer";
    u8 *data=malloc(size);
    if (!data) { osk_file_close(&file); return false; }
    init_step="maps58.idx read";
    s64 got=osk_file_read_at(&file,0,data,size);
    osk_file_close(&file);
    if (got!=size) { free(data); return false; }
    u32 count;
    memcpy(&count,data,4);
    init_step="maps58.idx records";
    bool ok=count>0 && count<=MAX_MAPS && size==4+20*count;
    map_count=1;
    for (unsigned i=1;ok && i<=count;i++) {
        typeof(*maps) *m=maps+i;
        u32 rgb;
        const u8 *p=data+4+20*(i-1);
        memcpy(&m->key,p,8); memcpy(&m->offset,p+8,4);
        memcpy(&m->w,p+12,2); memcpy(&m->h,p+14,2); memcpy(&rgb,p+16,4);
        if (m->w<8 || m->h<8 || m->w>128 || m->h>128 || (m->w&(m->w-1)) || (m->h&(m->h-1)) ||
            !m->key || map_hash[diffuse_slot(m->key)] || rgb>1) { ok=false; break; }
        m->rgb=rgb;
        m->stream=m->offset;
        map_hash[diffuse_slot(m->key)]=map_count++;
    }
    adaptive110=ok && maps110_open(data,size);
    free(data);
    if (!ok) return false;
    init_step="white texture";
    if (!C3D_TexInit(&maps[0].tex,8,8,GPU_RGB565)) return false;
    memset(maps[0].tex.data,255,128);
    C3D_TexFlush(&maps[0].tex);
    OSK_LOGI("CTR91 maps %u ok %d",map_count?map_count-1:0,ok);
    return ok;
}
static inline __attribute__((always_inline)) float model_uv(u16 h) {
    unsigned e=(h>>10)&31,m=h&1023;
    if (e==31) return 0;
    union { u32 bits; float f; } v={((u32)(h&0x8000)<<16)|((e+112)<<23)|(m<<13)};
    return e?v.f:(h&0x8000?-(float)m:(float)m)/16777216.f;
}
#include "uv169.h"
#include "probes168.h"
#include "vertices156.h"
typedef struct { WorldVertex96 v[LAND_NV]; float uv[LAND_NV][2]; } LandBatch;
#include "grid112.h"
#include "seams131.h"
typedef struct {
    WorldVertex96 v[MAX131*EDGE131*2];
    float uv[MAX131*EDGE131*2][2];
    u16 idx[MAX131*16*6];
} Join131;
static Join131 *join131;
static Patch131 patches131[LAND_QUADS],last131[LAND_QUADS];
static unsigned lastCount131,edges131,builds131,overflow131,submitted131;
typedef struct { Short112 v[LAND_NV]; float uv[LAND_NV][2]; } ShortBatch112;
static unsigned shortDraws112,orderedDraws112,matrixLoads112;
/* terrain_quad_indices() uses the same checkerboard for every OSKL quadrant. */
static u16 *land_full96;
typedef struct { u32 mesh,quad,stamp; float sun[3]; bool baked; } LandTag;
static LandTag land_cache[LAND_QUADS];
static unsigned land_hits,land_builds,land_rejected;
static unsigned land_acquire(u32 mesh,u32 quad) {
    unsigned oldest=LAND_QUADS;
    for (unsigned i=0;i<LAND_QUADS;i++) {
        LandTag *t=land_cache+i;
        if (t->mesh==mesh && t->quad==quad) return i;
        if (t->stamp!=epoch && (oldest==LAND_QUADS || t->stamp<land_cache[oldest].stamp)) oldest=i;
    }
    return oldest;
}
static struct {
    C3D_RenderTarget *top;
    shaderProgram_s shader;
    DVLB_s *binary;
    void *buffer;
    ModelFrame *models;
    unsigned model_frames,parts,tris;
    unsigned mapped,cutouts;
    unsigned submitted,textured,skipped,empty;
    unsigned room_frames,room_empty,last_parts;
    unsigned hits,batches,lods;
    u64 start;
    int matrix,color_scale,bones,skinned,four,decode;
    unsigned frames,draws;
} screen;

/* PICA expands unsigned bytes to 0..255. Restore float colours before
 * submitting actors, effects, and the final screen-space passes. */
static float tint185[3]={1,1,1};
static void attributes169(bool packed,bool shorts,bool compactUV) {
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs,0,shorts?GPU_SHORT:GPU_FLOAT,shorts?4:3);
    AttrInfo_AddLoader(attrs,1,packed?GPU_UNSIGNED_BYTE:GPU_FLOAT,4);
    AttrInfo_AddLoader(attrs,2,compactUV?GPU_SHORT:GPU_FLOAT,2);
    float k=packed?1.f/255.f:1.f;
    C3D_FVUnifSet(GPU_VERTEX_SHADER,screen.color_scale,k*tint185[0],k*tint185[1],k*tint185[2],k);
}
static void world_attributes112(bool packed,bool shorts) { attributes169(packed,shorts,false); }
static void world_layout96(bool packed) { world_attributes112(packed,false); }

#include "worldprobe93.h"
static bool probe93_active;
/* One uninterrupted run of indexed draws. Bind normally on the first
 * draw and whenever the layout changes. Adjacent draws share the same
 * linear allocation, so their physical offsets differ by the byte stride.
 * Mirror updates in Citro3D's current descriptor for later state restores. */
typedef struct {
    C3D_BufInfo *buf;
    unsigned first,layout,tex,state;
    bool colorize;
} DrawRun108;
static unsigned short_binds108,skipped_state108,skipped_tex108;
static inline void advance108(DrawRun108 *run,unsigned first,unsigned count) {
    C3D_BufCfg *cfg=run->buf->buffers;
    unsigned delta=first-run->first; /* unsigned wrap also handles backwards jumps */
    run->first=first;
    if (count==2) {
        cfg[0].offset+=delta*sizeof(WorldVertex96);
        cfg[1].offset+=delta*stride169;
    } else {
        cfg[0].offset+=delta*3*sizeof(float);
        cfg[1].offset+=delta*4;
        cfg[2].offset+=delta*2*sizeof(float);
        if (count==4) cfg[3].offset+=delta*4;
    }
    _Static_assert(sizeof(C3D_BufCfg)==3*sizeof(u32),"PICA buffer register layout");
    GPUCMD_AddIncrementalWrites(GPUREG_ATTRIBBUFFER0_OFFSET,(u32*)cfg,3*count-2);
    short_binds108++;
}
#include "dynamic92.h"
static bool exterior_init(void);
static bool precip93_init(void);
// PICA-SR style bilinear path. Keep the scene tilted, so the final pass
// copies clip space directly without another rotation or CPU readback.
static C3D_Tex low_tex;
static C3D_RenderTarget *low_target;
#include "scale93.h"
static bool scale_scene,adaptive93;
static Scale93 scale93;
/* Menus reuse the scene before HUD compositing, without advancing simulation. */
static bool menu93_scene,menu93_low,menu93_direct;
static unsigned scaled_frames;
static struct Blit { RwVertex v[4]; float uv[8]; } *blit;
static struct Reticle83 { RwVertex v[48]; float uv[96]; } *reticle83;
static bool fps93_enabled;
static bool fg151_indicator;
static unsigned fps93_value,output152;
/* One draw after the wide/upscale pass. Two banks keep the previous GPU
   submission immutable while the next one is prepared. */
typedef struct {
    /* At most two horizontal runs per 3-pixel row. */
    RwVertex v[6*181];
    float uv[6*181*2];
    unsigned value,n,src,dst,output;
    bool fg;
} Fps93;
static Fps93 *fps93;
static void fps93_rect(Fps93 *b,int x,int y,int w,int h,float color) {
    for (int i=0;i<6;i++) {
        int k=(int[]){0,1,2,2,1,3}[i];
        b->v[b->n++]=(RwVertex){{1-(y+(k&2?h:0))/120.f,1-(x+(k&1?w:0))/200.f,-.5f},
                                {color,color,color,1}};
    }
}
static void fps93_draw(void) {
    if (!fps93_enabled || !fps93) return;
    static const u8 glyph[][5]={
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},
        {7,4,6,4,4},{7,5,7,4,4},{7,4,7,1,7},{0,0,7,0,0},{4,2,1,2,4},{7,4,5,5,7},
        {2,4,4,4,2},{2,1,1,1,2}
    };
    Fps93 *b=fps93+(screen.submitted&1);
    unsigned src=menu93_low?320:400,dst=gfxIsWide()?800:400;
    if (!b->n || b->value!=fps93_value || b->src!=src || b->dst!=dst || b->fg!=fg151_indicator ||
        b->output!=output152) {
        b->output=output152;
        b->fg=fg151_indicator;
        b->src=src;
        b->dst=dst;
        b->value=fps93_value;
        b->n=0;
        int top=b->fg?23:4; /* expanded readout below the compass */
        fps93_rect(b,4,top,b->fg?160:108,16,.045f);
        unsigned digits[18],n=0;
        if (b->fg) {
            digits[n++]=b->output?b->output/10:13;
            digits[n++]=b->output?b->output%10:13;
            digits[n++]=16;
        }
        digits[n++]=b->value?b->value/10:13;
        digits[n++]=b->value?b->value%10:13;
        if (b->fg) digits[n++]=17;
        unsigned tail[]={10,11,12,src/100,src/10%10,0,14,dst/100,0,0,10,15};
        memcpy(digits+n,tail,(b->fg?12:10)*sizeof *tail);
        for (unsigned i=0;i<(b->fg?18:12);i++) for (int y=0;y<5;y++) {
            unsigned bits=glyph[digits[i]][y];
            for (int x=0;x<3;) {
                if (!(bits&(4>>x))) { x++; continue; }
                int first=x++;
                while (x<3 && (bits&(4>>x))) x++;
                fps93_rect(b,7+8*i+(i>=n?4:0)+(i>=n+3?4:0)+(i>=n+10?4:0)+2*first,top+3+2*y,2*(x-first),2,1);
            }
        }
        GSPGPU_FlushDataCache(b,sizeof *b);
    }
    C3D_BufInfo *buf=C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf,b->v,sizeof(RwVertex),2,0x10);
    BufInfo_Add(buf,b->uv,8,1,2);
    C3D_DrawArrays(GPU_TRIANGLES,0,b->n);
}
static bool prompt93_draw(void);
static void prompt93_free(void);
static void subtitles96_draw(void);
static void subtitles96_free(void);
#include "hud95_state.h"
static void hud95_draw(const Hud95 *s);
static void hud95_free(void);
static void title123_start(bool enable);
static bool title123_draw(void);
static void title123_free(void);
static void aim83(void) {
    if (osk_app_race_menu_open()) return;
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    C3D_FogGasMode(GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    C3D_Mtx m;
    Mtx_Identity(&m);
    C3D_BindProgram(&screen.shader);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&m);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_REPLACE);
    if (title123_draw()) {
        subtitles96_draw();
        return;
    }
    const Hud95 *hud=ctr95_hud();
    bool visible=hud->visible && !osk_dialogue_active() && !osk_app_player_dead() &&
                 osk_ui_settings()->hud_opacity>0 && !osk_ui_active();
    bool aim=visible && osk_ui_settings()->crosshair;
    if (aim && reticle83) {
        C3D_BufInfo *buf=C3D_GetBufInfo();
        BufInfo_Init(buf);
        BufInfo_Add(buf,reticle83->v,sizeof(RwVertex),2,0x10);
        BufInfo_Add(buf,reticle83->uv,8,1,2);
        C3D_DrawArrays(GPU_TRIANGLES,0,48);
    }
    fps93_draw();
    if (visible) hud95_draw(hud);
    if (aim) prompt93_draw();
    subtitles96_draw();
}
static void init_scale(void) {
    blit=linearAlloc(sizeof *blit);
    if (!blit || !C3D_TexInitVRAM(&low_tex,256,512,GPU_RGBA8)) return;
    low_target=C3D_RenderTargetCreateFromTex(&low_tex,GPU_TEXFACE_2D,0,GPU_RB_DEPTH24_STENCIL8);
    if (!low_target) return;
    C3D_TexSetFilter(&low_tex,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(&low_tex,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
    for (unsigned i=0;i<4;i++) {
        blit->v[i]=(RwVertex){{i&1?1:-1,i&2?1:-1,-.5f},{1,1,1,1}};
        blit->uv[i*2]=(i&1?191.5f:.5f)/256;
        blit->uv[i*2+1]=(i&2?511.5f:192.5f)/512;
    }
    GSPGPU_FlushDataCache(blit,sizeof *blit);
}
static void upscale(void) {
    C3D_FrameDrawOn(screen.top);
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    C3D_FogGasMode(GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    C3D_Mtx ortho;
    Mtx_Identity(&ortho);
    C3D_BindProgram(&screen.shader);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&ortho);
    C3D_TexBind(0,&low_tex);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_BufInfo *buf=C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf,blit->v,sizeof(RwVertex),2,0x10);
    BufInfo_Add(buf,blit->uv,8,1,2);
    C3D_TexEnvSrc(env,C3D_Both,GPU_TEXTURE0,0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_REPLACE);
    C3D_DrawArrays(GPU_TRIANGLE_STRIP,0,4);
    scaled_frames++;
}
#include "wide93.h"
#include "fg151.h"
static bool land_init(void) {
    /* MQ101 after character creation exceeds 65536 command words when
     * multiple skinned crowds upload their bone palettes in one frame. */
    if (!C3D_Init(2*C3D_DEFAULT_CMDBUF_SIZE)) return false;
    screen.top=C3D_RenderTargetCreate(240,400,GPU_RB_RGBA8,GPU_RB_DEPTH24_STENCIL8);
    if (!screen.top) return false;
    init_scale();
    reticle83=linearAlloc(sizeof *reticle83);
    fps93=linearAlloc(2*sizeof *fps93);
    if (fps93) memset(fps93,0,2*sizeof *fps93);
    if (reticle83) {
        memset(reticle83,0,sizeof *reticle83);
        for (int i=0;i<48;i++) {
            int k=(int[]){0,1,2,2,1,3}[i%6],arm=i/6;
            float c=i<24?.12f:.94f;
            float x=(k&1?5.f:1.5f)*(arm&1?-1:1);
            float y=(k&2?1:-1)*(i<24?1.15f:.55f);
            reticle83->v[i]=(RwVertex){{(arm&2?y:x)/120,(arm&2?x:y)/200,-.5f},{c,c,c,1}};
        }
        GSPGPU_FlushDataCache(reticle83,sizeof *reticle83);
    }
    C3D_RenderTargetSetOutput(screen.top,GFX_TOP,GFX_LEFT,GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
        GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
    wide93_init();
    screen.binary=DVLB_ParseFile((u32 *)_binary_surface_shbin_start,_binary_surface_shbin_end-_binary_surface_shbin_start);
    if (!screen.binary || R_FAILED(shaderProgramInit(&screen.shader)) ||
        R_FAILED(shaderProgramSetVsh(&screen.shader,&screen.binary->DVLE[0]))) return false;
    screen.matrix=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"projection");
    if (mode138) {
        plantBin138=DVLB_ParseFile((u32 *)_binary_plants138_shbin_start,
                                  _binary_plants138_shbin_end-_binary_plants138_shbin_start);
        if (!plantBin138 || plantBin138->numDVLE!=2 || R_FAILED(shaderProgramInit(&plantShader138)) ||
            R_FAILED(shaderProgramSetVsh(&plantShader138,&plantBin138->DVLE[0])) ||
            R_FAILED(shaderProgramSetGsh(&plantShader138,&plantBin138->DVLE[1],4))) return false;
    }
    screen.color_scale=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"colorScale");
    screen.bones=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"bones");
    screen.skinned=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"skinned");
    screen.four=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"four");
    screen.decode=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"uvDecode");
    if (screen.decode<0 || screen.decode>=C3D_FVUNIF_COUNT) return false;
    C3D_FVUnifSet(GPU_VERTEX_SHADER,screen.decode,1,1,1,1);
    if (screen.four<0x68) return false;
    C3D_BoolUnifSet(GPU_VERTEX_SHADER,screen.four,false);
    if (screen.bones<0 || screen.bones+90>C3D_FVUNIF_COUNT || screen.skinned<0x68) return false;
    C3D_BoolUnifSet(GPU_VERTEX_SHADER,screen.skinned,false);
    if (screen.color_scale<0) return false;
    C3D_FVUnifSet(GPU_VERTEX_SHADER,screen.color_scale,1,1,1,1);
    OSK_LOGI("CTR96 world vertex %u bytes saved %u bytes linear", (unsigned)sizeof(WorldVertex96),
             (unsigned)((sizeof(RwVertex)-sizeof(WorldVertex96))*(CAP+LAND_QUADS*LAND_NV)));
    unsigned land_bytes112=(short112?sizeof(ShortBatch112):sizeof(LandBatch))*LAND_QUADS;
    screen.buffer=linearMemAlign(land_bytes112,128);
    if (seams131) {
        join131=linearMemAlign(sizeof *join131,128);
        if (!join131) return false;
        for (unsigned e=0;e<MAX131;e++) for (unsigned j=0;j<16;j++) {
            unsigned a=2*(EDGE131*e+j);
            u16 indices[]={a,a+1,a+2,a+2,a+1,a+3};
            memcpy(join131->idx+6*(16*e+j),indices,sizeof indices);
        }
        GSPGPU_FlushDataCache(join131->idx,sizeof join131->idx);
    }
    OSK_LOGI("CTR112 short %u strips %u LAND bytes %u",short112,order112,land_bytes112);
    stride169=8;
    screen.models=linearMemAlign(sizeof(ModelFrame)+CAP*stride169,128);
    if (pages170) pool170=linearMemAlign(POOL170,128);
    coarse=linearAlloc(2*LAND_NI*sizeof(u16));
    if (!coarse) return false;
    land_full96=NULL;
    build_coarse();
    distant=coarse+((coarse_count+63)&~63);
    if (distant+112*3>coarse+LAND_NI) return false;
    build_distant();
    if (distant_count!=112*3) return false;
    init_step="vertex buffers";
    if (screen.matrix<0 || !screen.buffer || !screen.models) return false;
    init_step="maps58.idx";
    if (!load_maps()) return false;
    init_step="dynamic arena";
    if (!dyn_init()) return false;
    // Keep only one asset file open at a time during startup on hardware.
    baked_ready=load_baked();
    OSK_LOGI("CTR91 LAND baked %d free %lu KiB",baked_ready,(unsigned long)linearSpaceFree()/1024);
    init_step="actors31.bin";
    { FILE *ga=fopen("sdmc:/3ds/OpenSK/actors_npc.osk","rb");
      if (ga) { fclose(ga); resident_skip=true; }
      OSK_LOGI("CTR92 actors %s",resident_skip?"engine":"resident fallback"); }
    if (!residents_init()) return false;
    init_step="exterior";
    if (!exterior_init()) return false;
    init_step="precip93";
    if (!precip93_init()) return false;
    fx95_init();
    OSK_LOGI("CTR108 VRAM scene init %u KiB free",(unsigned)(vramSpaceFree()/1024));
    return true;
}

#include "occlusion.h"
typedef struct {
    const OskDrawItem *item;
    float score;
    unsigned key,mask;
    float dist2,scale2,x,y,z;
    unsigned slot;
    bool prior;
    OskMeshLodRange range;
    unsigned previous;
} ModelChoice;
static unsigned inside_parts;
#include "clusters.h"
#include "clip109.h"
#include "worker109.h"
typedef struct {
    u64 visible;
    unsigned first,len,delta,start,count,generation;
} Packet;
static unsigned tail[2],generation[2],packet_hits,packet_misses,avoided;
typedef struct {
    Packet packet[2];
    unsigned pinned,vertices;
    float scale169;
    bool local;
    u32 mesh,sub,offset; float world[12],sun[3],light_sun[3]; ClipBox *box; u32 first,capacity;
} CachedPart;
static unsigned index_hits,index_misses,index_copied;
static bool packet_matches96(const Packet *p,unsigned slot,unsigned first,unsigned len,unsigned delta,u64 visible) {
    return p->count && p->generation==generation[slot] && p->first==first &&
           p->len==len && p->delta==delta && p->visible==visible;
}
static CachedPart cache[1024];
#include "batches171.h"
enum { RIGID152=1u<<24 }; /* bit 22 now belongs to the texture id */
_Static_assert(MAX_MAPS*512+511<RIGID152,"first-person flag overlaps texture id");
#include "pages170.h"
typedef struct { unsigned key,first,start,end,transform; bool one_sided; u8 plant; float uvScale; bool native; } Batch;
static struct {
    Batch batches[MODEL_PARTS];
    struct { u32 mesh,sub,key,slot,count; float world[12],scale[3],bias[3]; } item[MODEL_PARTS];
    float planes[5][4],eye[3],sun[3],ty;
    unsigned count,nb,ni,calls,mapped,cutouts,base,lod,clip;
} saved;
static unsigned candidates_seen,budget_skips,budget_lost,alpha_skips,kept_parts;
static unsigned indoor_budget117,indoor_maps117,indoor_ahead117,indoor_seams117,indoor_wait117;
static unsigned indoor_parts117,indoor_vertices117,indoor_indices117;
static u16 previous_slot[1024];
static unsigned part_hash(u32 mesh,unsigned sub,const float *w) {
    u32 hash=(mesh>>7)^sub;
    for (int k=3;k<12;k+=4) { u32 bits; memcpy(&bits,w+k,4); hash=hash*31+(bits>>6); }
    return (hash^(hash>>16))&1023;
}
// Compare the instance transform, not the draw-list address: that storage
// is recycled every tick. Mesh invalidation also invalidates saved.count.
static unsigned selected_last_frame(const OskDrawItem *d,const float *w) {
    if (!saved.count) return false;
    unsigned slot=part_hash(d->mesh,d->submesh,w);
    while (previous_slot[slot]) {
        unsigned i=previous_slot[slot]-1;
        if (saved.item[i].mesh==d->mesh && saved.item[i].sub==d->submesh &&
            !memcmp(saved.item[i].world,w,sizeof saved.item[i].world)) return i+1;
        slot=(slot+1)&1023;
    }
    return false;
}
static unsigned reused;
static unsigned cursor,arena_end=CAP,gap_reuses,gap_vertices;
static unsigned retained_vertices,built_vertices,transformed_vertices,transformed_parts;
// Claim a slot for each selected part before sizing this frame's allocation.
// Exact hits stay immutable. A non-pinned instance of the same mesh/submesh can
// instead be refreshed in place after the frame fence; this preserves its UVs
// and avoids relighting while the object-space sun is within the old tolerance.
static unsigned claim_part(const OskDrawItem *d,const float *w,const float *sun,bool *moved) {
    *moved=false;
    /* Translation changes every tick. Hash only the immutable geometry;
       compare transforms within the bucket before reusing a moving slot.
       Extend the probe only when every slot is already in use this frame. */
    unsigned hash=(((d->mesh>>4)^d->submesh)*2654435761u)>>22;
    unsigned victim=1024,candidate=1024;
    for (unsigned j=0;j<8 || victim==1024;j++) {
        unsigned slot=(hash+j)&1023;
        CachedPart *c=cache+slot;
        if (c->pinned==epoch) continue;
        if (c->mesh==d->mesh && c->sub==d->submesh) {
            if (!memcmp(c->world,w,sizeof c->world) &&
                fabsf(c->sun[0]-sun[0])<.003f && fabsf(c->sun[1]-sun[1])<.003f && fabsf(c->sun[2]-sun[2])<.003f) {
                c->pinned=epoch;
                return slot;
            }
            if (candidate==1024) candidate=slot;
        }
        if (victim==1024 || !c->mesh || (cache[victim].mesh && c->pinned<cache[victim].pinned))
            victim=slot;
    }
    if (candidate!=1024) {
        cache[candidate].pinned=epoch;
        *moved=true;
        return candidate;
    }
    /* At most MODEL_PARTS slots can be pinned in a 1024-entry table. */
    cache[victim].mesh=0;
    cache[victim].pinned=epoch;
    return victim;
}

// Return the first modified vertex, including any moved by compaction.
static struct {
    unsigned moved,peak,windows,avoided;
    u64 ticks;
} arena154;
static unsigned reserve_vertices(ModelFrame *b,unsigned need) {
    if (need<=arena_end-cursor) return cursor;
    CachedPart *live[MODEL_PARTS];
    unsigned n=0;
    for (unsigned i=0;i<1024;i++) {
        CachedPart *c=cache+i;
        if (!c->mesh || c->pinned!=epoch) continue;
        unsigned j=n++;
        while (j && live[j-1]->offset>c->offset) { live[j]=live[j-1]; j--; }
        live[j]=c;
    }
    // Find a contiguous run between pinned parts. Older frames may still
    // reference it, so fence before recycling even when no vertices move.
    unsigned start=0,largest=0,base=0;
    for (unsigned i=0;i<=n;i++) {
        unsigned end=i<n?live[i]->offset:CAP;
        if (end-start>largest) { largest=end-start; base=start; }
        if (i<n) start=end+live[i]->vertices;
    }
    model_fence149();
    if (largest>=need) {
        cursor=base;
        arena_end=base+largest;
        gap_reuses++;
        gap_vertices+=CAP-largest;
        bool reset_boxes=box_cursor>BOX_CAP*3/4;
        for (unsigned i=0;i<1024;i++) {
            CachedPart *c=cache+i;
            if (!c->mesh) continue;
            if (c->offset<arena_end && c->offset+c->vertices>base) c->mesh=0;
            if (reset_boxes) c->box=NULL;
        }
        if (reset_boxes) box_cursor=0;
        return cursor;
    }
    /* A window [left,right) contains the live spans between two gaps,
       including both gaps. Advance its left edge while enough slack remains.
       This minimizes copied vertices in one linear pass; the full arena is
       always a valid candidate by the selection budget. */
    u64 then=svcGetSystemTick();
    unsigned left=0,lo=0,hi=n,used=0,best=CAP,base154=0,end154=CAP;
    for (unsigned right=0;right<=n;right++) {
        unsigned end=right<n?live[right]->offset:CAP;
        if (right) used+=live[right-1]->vertices;
        while (left<right) {
            unsigned begin=left?live[left-1]->offset+live[left-1]->vertices:0;
            if (end-begin-used<need) break;
            if (used<best || (used==best && end-begin>end154-base154)) {
                best=used; lo=left; hi=right; base154=begin; end154=end;
            }
            used-=live[left++]->vertices;
        }
    }
    bool reset=box_cursor>BOX_CAP*3/4;
    for (unsigned i=0;i<1024;i++) {
        CachedPart *c=cache+i;
        if (!c->mesh) continue;
        if (c->pinned!=epoch && c->offset<end154 && c->offset+c->vertices>base154)
            c->mesh=0;
        if (reset) c->box=NULL;
    }
    if (reset) box_cursor=0;
    wrap_waits++;
    arena_end=end154;
    cursor=base154;
    unsigned moved=0;
    for (unsigned i=lo;i<hi;i++) {
        CachedPart *c=live[i];
        if (cursor!=c->offset) {
            memmove(b->v+cursor,b->v+c->offset,c->vertices*sizeof b->v[0]);
            memmove(b->uv+cursor*stride169,b->uv+c->offset*stride169,c->vertices*stride169);
            moved+=c->vertices;
        }
        c->offset=cursor;
        cursor+=c->vertices;
        // World-space boxes are independent of arena offsets. Packets check delta.
    }
    unsigned packed=0;
    for (unsigned i=0;i<n;i++) packed+=live[i]->vertices;
    retained_vertices+=packed;
    arena154.windows++;
    arena154.avoided+=packed-best;
    arena154.moved+=moved;
    if (moved>arena154.peak) arena154.peak=moved;
    arena154.ticks+=svcGetSystemTick()-then;
    return base154;
}
static void invalidate_mesh(u32 mesh) {
    if (seams131) for (unsigned i=0;i<lastCount131;i++)
        if (last131[i].mesh==mesh) { lastCount131=0; break; }
    skin_forget93(mesh);
    if (pool170) for (unsigned i=0;i<256;i++) if (tags170[i].mesh==mesh) tags170[i].mesh=0;
    saved.count=0;
    for (unsigned i=0;i<LAND_QUADS;i++) if (land_cache[i].mesh==mesh) land_cache[i].mesh=0;
    for (unsigned i=0;i<1024;i++) if (cache[i].mesh==mesh) cache[i].mesh=0;
}
static unsigned sorted120;
// Stable typed merge: no indirect comparator or byte-wise swaps on ARM11.
static inline __attribute__((always_inline)) void order_parts(ModelChoice **a,unsigned n,bool material) {
    static ModelChoice *tmp[2048];
    ModelChoice **src=a,**dst=tmp;
    /* A material key has a decal flag, texture id and 9 coverage bits. Keep equal
       materials in projected-area order, including across moving cameras. */
    if (sort120 && material && n>=128) {
        unsigned bits=24;
        for (unsigned shift=0;shift<bits;shift+=8) {
            u16 offsets[256]={0};
            for (unsigned i=0;i<n;i++) {
                unsigned key=src[i]->key;
                if (key>>24) bits=32;
                offsets[(key>>shift)&255]++;
            }
            unsigned sum=0;
            for (unsigned i=0;i<256;i++) {
                unsigned length=offsets[i];
                offsets[i]=sum;
                sum+=length;
            }
            for (unsigned i=0;i<n;i++) dst[offsets[(src[i]->key>>shift)&255]++]=src[i];
            ModelChoice **swap=src; src=dst; dst=swap;
        }
        if (src!=a) memcpy(a,src,n*sizeof *a);
        sorted120+=n;
        return;
    }
    for (unsigned w=1;w<n;w*=2) {
        for (unsigned start=0;start<n;start+=2*w) {
            unsigned mid=start+w<n?start+w:n,end=start+2*w<n?start+2*w:n;
            unsigned i=start,j=mid;
            for (unsigned k=start;k<end;k++) {
                bool left=j==end || (i<mid && (material?src[i]->key<=src[j]->key:src[i]->score>=src[j]->score));
                dst[k]=left?src[i++]:src[j++];
            }
        }
        ModelChoice **swap=src; src=dst; dst=swap;
    }
    if (src!=a) memcpy(a,src,n*sizeof *a);
}
// ARM11 parallel halfword add. The batch limit guarantees both indices fit.
static inline void rebase_indices(u16 *out,const u16 *in,unsigned count,unsigned delta) {
    if (!delta) { memcpy(out,in,count*sizeof *in); return; }
    unsigned pair=delta|(delta<<16);
    while (count>=2) {
        u32 value;
        memcpy(&value,in,4);
        __asm__("uadd16 %0,%1,%2":"=r"(value):"r"(value),"r"(pair):"cc");
        memcpy(out,&value,4);
        in+=2; out+=2; count-=2;
    }
    if (count) *out=*in+delta;
}
typedef struct { unsigned parts,unindexed,unloaded; } Preload96;
static const float identity111[]={1,0,0,0,0,1,0,0,0,0,1,0};
static ModelChoice *modelChoices111[2048];
/* Read only the published draw list and last frame's selection. Do not
 * resolve materials, stream textures or touch GPU state on the worker. */
static unsigned collect111(const OskAppFrame *f,float tx,float ty) {
    u64 scan144=sample144?svcGetSystemTick():0;
    static ModelChoice records[2048];
    ModelChoice **choices=modelChoices111;
    float norm_x=sqrtf(1+tx*tx),norm_y=sqrtf(1+ty*ty);
    unsigned count=0;
    for (unsigned i=0;i<f->draws.count && count<2048;i++) {
        const OskDrawItem *d=f->draws.items+i;
        if ((d->pass!=OSK_PASS_OPAQUE && d->pass!=OSK_PASS_ALPHA_TEST) || !d->mesh || d->lod || d->bones || d->particles) continue;
        const OskMeshHeader *h=(const void *)(uintptr_t)d->mesh;
        if (h->magic!=OSK_MESH_MAGIC || d->submesh>=h->submesh_count ||
            (h->vertex_format!=OSK_VF_STATIC && h->vertex_format!=OSK_VF_STATIC_NM)) continue;
        const u8 *base=(const u8 *)h;
        const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
        // Prioritize visible projected area rather than material order under the frame cap.
        const float *p=s->sphere;
        float delta[3],scale2=1;
        for (int k=0;k<3;k++) {
            const float *r=d->world?d->world+4*k:NULL;
            delta[k]=(r?r[0]*p[0]+r[1]*p[1]+r[2]*p[2]+r[3]:p[k])-f->view.cam_pos[k];
            if (r && !k) scale2=r[0]*r[0]+r[1]*r[1]+r[2]*r[2];
        }
        float radius2=p[3]*p[3]*scale2;
        const float *v=f->view.view;
        float depth=-(delta[0]*v[8]+delta[1]*v[9]+delta[2]*v[10]);
        if (depth<0 && depth*depth>radius2) continue;
        float dist2=1+delta[0]*delta[0]+delta[1]*delta[1]+delta[2]*delta[2];
        // A cell can submit many offscreen parts of one building. Reject only
        // spheres entirely outside the actual tilted top-screen projection.
        float x=delta[0]*v[0]+delta[1]*v[1]+delta[2]*v[2];
        float y=delta[0]*v[4]+delta[1]*v[5]+delta[2]*v[6];
        float dx=fabsf(x)-depth*tx,dy=fabsf(y)-depth*ty;
        if ((dx>0 && dx*dx>radius2*(1+tx*tx)) || (dy>0 && dy*dy>radius2*(1+ty*ty))) continue;
        // A sphere entirely on the inside of a plane needs no child tests
        // against it. Work in pairs for the horizontal and vertical sides.
        unsigned mask=31;
        if (s->index_count>=GROUP_INDICES*4) {
            float radius=sqrtf(radius2)+1;
            if (depth>radius) mask&=~1u;
            if (depth*tx+x>radius*norm_x) mask&=~2u;
            if (depth*tx-x>radius*norm_x) mask&=~4u;
            if (depth*ty+y>radius*norm_y) mask&=~8u;
            if (depth*ty-y>radius*norm_y) mask&=~16u;
        }
        unsigned previous=selected_last_frame(d,d->world?d->world:identity111);
        bool prior=previous!=0;
        // A newcomer needs ~20% more projected radius to displace an
        // existing instance. Never bypass frustum or depth rejection.
        float score=radius2/dist2*(prior?(stable129?1.69f:1.44f):1.f);
        /* Large nearby opaque pieces first when a room exceeds the index
           budget. Size is a proxy; the draw list has no wall/floor tag. */
        if (f->interior && d->pass==OSK_PASS_OPAQUE && radius2>=160.f*160.f &&
            dist2<=radius2*2.f+2.f*640.f*640.f) score*=2.f;
        records[count]=(ModelChoice){d,score,0,mask,dist2,scale2,x,y,depth,0,prior,{0},previous};
        choices[count]=records+count;
        count++;
    }
    if (sample144) {
        u64 now=svcGetSystemTick();
        ticks144[SCAN144]+=now-scan144;
        scan144=now;
    }
    order_parts(choices,count,false);
    if (sample144) ticks144[RANK144]+=svcGetSystemTick()-scan144;
    return count;
}
static void build149(void *unused);
static void flush149(void);
static void prepare_models(const OskAppFrame *f,float ty,Preload96 *preload,unsigned count) {
    u64 mark144=stamp144();
    unsigned nv=0,ni=0;
    ModelChoice **choices=modelChoices111;
    unsigned selected=0;
    if (!preload) candidates_seen+=count;
    for (unsigned i=0;i<count;i++) {
        const OskDrawItem *d=choices[i]->item;
        const u8 *base=(const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h=(const void *)base;
        const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
        if (!s->index_count) continue;
        ModelChoice *part=choices[i];
        unsigned limit=MODEL_NV+(part->prior?KEEP_NV:0);
        /* Use existing arena slack only indoors. Retain the same hysteresis
           and leave 5k vertices free even when all selections are retained. */
        if (residency121 && f->interior) limit=CAP-5000-(part->prior?0:KEEP_NV);
        // LOD shares the original vertex buffer but consumes fewer indices.
        unsigned last=stable129 && part->previous?saved.item[part->previous-1].count:0;
        part->range=detail_range(h,s,d,part->dist2,part->scale2,120.f/ty,f->interior,last);
        bool full=selected>=(f->interior?MODEL_PARTS:OUTDOOR_PARTS);
        if (full || nv+s->vertex_count>limit || part->range.index_count>MODEL_NI-ni) {
            if (preload) continue;
            budget_skips++;
            if (f->interior) {
                indoor_budget117++;
                if (full) indoor_parts117++;
                else if (nv+s->vertex_count>limit) indoor_vertices117++;
                else indoor_indices117++;
            }
            budget_lost+=choices[i]->prior;
            continue;
        }
        if (s->material>=h->material_count) continue;
        const OskMaterial *mat=(const OskMaterial *)(base+h->material_offset)+s->material;
        if (dyn_owns_static(d,mat)) continue; /* dynamic92.h owns effects and filters refraction */
        if (mat->flags&OSK_MAT_SHADER_ANIM) {
            unsigned j=0;
            while (j<dyn_fx_count && dyn_fx[j].d!=d) ++j;
            if (j<dyn_fx_count) continue;
        }
        u64 lookup144=stamp144();
        unsigned tex=lookup_map(mat->diffuse_key);
        split144(LOOKUP144,&lookup144);
        if (!preload && f->interior && mat->diffuse_key && !tex) indoor_maps117++;
        if (preload && mat->diffuse_key && !tex) {
            if (ctr_sky_map(mat->diffuse_key)) preload->unloaded++;
            else preload->unindexed++;
        }
        bool cut=mat->flags&OSK_MAT_ALPHA_TEST;
        if (cut && !tex) { if (!preload) alpha_skips++; continue; }
        if (!preload && osk_synth_kind(h)==OSK_SYNTH_GRASS) {
            const OskMeshHeader *tpl=(s->flags&PLANT138)?templates138[s->flags&63]:NULL;
            grassParts127++;
            grassVertices127+=tpl?tpl->vertex_count*(s->vertex_count/4):s->vertex_count;
            grassTris127+=tpl?tpl->index_count/3*(s->vertex_count/4):part->range.index_count/3;
            if (!tpl && grass127 && (d->submesh&1)) duplicates127+=s[-1].vertex_count;
        }
        if (!preload) kept_parts+=choices[i]->prior;
        choices[selected]=choices[i];
        unsigned overlay=cut && !osk_synth_kind(h)?decal142(mat,f->interior):0;
        if (fg151.enabled && f->fp_count && first152(f,d)) overlay|=RIGID152;
        choices[selected++]->key=overlay | (tex*512+(cut?256+mat->alpha_ref:0));
        nv+=s->vertex_count;
        ni+=part->range.index_count;
    }
    if (preload) { preload->parts=selected; return; }
    split144(SELECT144,&mark144);
    order_parts(choices,selected,true);
    split144(SORT144,&mark144);
    job149.frame=f;
    job149.count=count;
    job149.selected=selected;
    job149.indices=ni;
    job149.ty=ty;
    job149.blocked=0;
    if (geometry149 && ctr_anim148_ready() && selected>=32 && !level_probe95 && !acquired) {
        reset156();
        LightEvent_Init(&job149.fence,RESET_ONESHOT);
        job149.active=job149.needsFence=true;
        ctr_geometry149_start(build149,NULL);
    } else {
        build149(NULL);
        flush149();
    }
}
static void build149(void *unused) {
    (void)unused;
    const OskAppFrame *f=job149.frame;
    const bool batches171=cities171 && !f->interior && city171(f->location_form);
    static bool previous171;
    if (previous171!=batches171) {
        /* A short mask cannot certify a long packet across mode changes. */
        generation[0]++;
        generation[1]++;
        saved.count=0;
        previous171=batches171;
    }
    float ty=job149.ty;
    unsigned selected=job149.selected,nv=0,ni=job149.indices,calls=0;
    unsigned moved_first96=CAP,moved_last96=0;
    ModelFrame *b=screen.models;
    ModelChoice **choices=modelChoices111;
    if (job149.active) job149.start=svcGetSystemTick();
    u64 mark144=model_stamp149();
    // lookup_map has pinned the current textures. Never retain streamer pointers.
    Batch *batches=saved.batches;
    unsigned nb=0,dirty=cursor;
    bool reuse=selected && selected==saved.count && saved.ty==ty &&
        !memcmp(saved.planes,planes,sizeof planes) &&
        !memcmp(saved.eye,f->view.cam_pos,sizeof saved.eye) &&
        !memcmp(saved.sun,f->view.sun_dir,sizeof saved.sun);
    for (unsigned i=0;i<selected && reuse;i++) {
        const OskDrawItem *d=choices[i]->item;
        reuse=saved.item[i].mesh==d->mesh && saved.item[i].sub==d->submesh &&
            saved.item[i].key==choices[i]->key &&
            saved.item[i].count==choices[i]->range.index_count &&
            !memcmp(saved.item[i].world,d->world?d->world:identity111,sizeof identity111);
    }
    unsigned write_start=0;
    if (reuse) {
        ni=saved.ni; calls=saved.calls;
        screen.mapped+=saved.mapped; screen.cutouts+=saved.cutouts;
        base_tri+=saved.base; lod_saved+=saved.lod; clip_saved+=saved.clip;
        reused++;
        goto submit;
    }
    // Alternate on actual writes, not frame parity: reused frames keep the bank.
    bank^=1;
    // Only append to the inactive bank. Even if every packet misses, the
    // sum of the selected LOD index counts fits before the next wrap.
    if (tail[bank]+ni>MODEL_NI) {
        tail[bank]=0;
        generation[bank]++;
    }
    write_start=tail[bank];
    blocker_count=probes=0;
    lod_begin();
    saved.count=selected; saved.ty=ty;
    memset(previous_slot,0,sizeof previous_slot);
    memcpy(saved.planes,planes,sizeof planes);
    memcpy(saved.eye,f->view.cam_pos,sizeof saved.eye);
    memcpy(saved.sun,f->view.sun_dir,sizeof saved.sun);
    unsigned mapped=screen.mapped,cutouts=screen.cutouts,base0=base_tri,lod0=lod_saved,clip0=clip_saved;
    unsigned need_vertices=0;
    bool native170=pool170 && pipeline161 && !f->interior && !lighting135;
    if (native170 && used170>POOL170*3/4) {
        model_fence149();
        reset170();
        resets170++;
    }
    static bool moved96[MODEL_PARTS];
    /* Protect exact instances before newcomers can recycle their slots.
       Previous indices were resolved during collection, before resetting the hash. */
    if (pin128) for (unsigned i=0;i<selected;i++) {
        ModelChoice *p=choices[i];
        p->slot=1024;
        if (!p->previous) continue;
        unsigned slot=saved.item[p->previous-1].slot;
        if (slot>=1024) continue;
        CachedPart *c=cache+slot;
        const OskDrawItem *d=p->item;
        if (c->pinned==epoch || c->mesh!=d->mesh || c->sub!=d->submesh ||
            memcmp(c->world,d->world?d->world:identity111,sizeof c->world)) continue;
        c->pinned=epoch;
        p->slot=slot;
        const float *sun=f->view.sun_dir;
        moved96[i]=fabsf(c->sun[0]-sun[0])>=.003f || fabsf(c->sun[1]-sun[1])>=.003f ||
                   fabsf(c->sun[2]-sun[2])>=.003f;
        pinned128++;
    }
    for (unsigned i=0;i<selected;i++) {
        if (native170 && (!i || choices[i-1]->key!=choices[i]->key) &&
            (i+1==selected || choices[i+1]->key!=choices[i]->key) &&
            resident170(choices[i],f->view.sun_dir)) continue;
        if (pin128 && choices[i]->slot!=1024) continue;
        const OskDrawItem *d=choices[i]->item;
        bool moved=false;
        unsigned slot=claim_part(d,d->world?d->world:identity111,f->view.sun_dir,&moved);
        choices[i]->slot=slot;
        moved96[i]=moved;
        if (!cache[slot].mesh) {
            const u8 *base=(const void *)(uintptr_t)d->mesh;
            const OskMeshHeader *h=(const void *)base;
            const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
            need_vertices+=s->vertex_count;
            cache[slot].scale169=1.f;
            if (uv169 && !((s->flags&PLANT138) && osk_synth_kind(h)==OSK_SYNTH_GRASS)) {
                const OskMaterial *mat=(const OskMaterial *)(base+h->material_offset)+s->material;
                cache[slot].scale169=scale169(base+h->vertex_offset+s->vertex_first*h->vertex_stride,
                                              s->vertex_count,h->vertex_stride,mat);
                parts169++;
                if (cache[slot].scale169<2048.f) wide169++;
            }
        }
    }
    dirty=reserve_vertices(b,need_vertices);
    model_split149(CACHE144,&mark144);
    bool split156=job149.active && !lighting135 && need_vertices>=2048;
    if (split156) {
        u64 start=svcGetSystemTick();
        unsigned offset=cursor;
        for (unsigned i=0;i<selected;i++) {
            ModelChoice *choice=choices[i];
            if (choice->slot>=1024 || cache[choice->slot].mesh) continue;
            const OskDrawItem *d=choice->item;
            const u8 *base=(const void *)(uintptr_t)d->mesh;
            const OskMeshHeader *h=(const void *)base;
            const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
            if (!((s->flags&PLANT138) && osk_synth_kind(h)==OSK_SYNTH_GRASS)) {
                const OskMaterial *mat=(const OskMaterial *)(base+h->material_offset)+s->material;
                for (unsigned j=0;j<s->vertex_count;j+=CHUNK156) {
                    unsigned left=s->vertex_count-j;
                    work156.spans[work156.count++]=(Span156){h,mat,d->world?d->world:identity111,
                        base+h->vertex_offset+(s->vertex_first+j)*h->vertex_stride,
                        offset+j,left<CHUNK156?left:CHUNK156,cache[choice->slot].scale169};
                }
            }
            offset+=s->vertex_count;
        }
        if (work156.count) {
            dispatch156(b,f->view.sun_dir);
            work156.elapsed+=svcGetSystemTick()-start;
            /* report144 subtracts all vertex time from INDEX144. Keep the
               inclusive packet timer running across the shared pass. */
            u64 shared144=mark144;
            model_split149(VERT144,&shared144);
        } else split156=false;
    }
    ni=0;
    for (unsigned i=0;i<selected;i++) {
        const ModelChoice *choice=choices[i];
        const OskDrawItem *d=choice->item;
        const u8 *base=(const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h=(const void *)base;
        const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
        const OskMaterial *mat=(const OskMaterial *)(base+h->material_offset)+s->material;
        const float *w=d->world?d->world:identity111;
        saved.item[i].mesh=d->mesh; saved.item[i].sub=d->submesh;
        saved.item[i].key=choice->key;
        saved.item[i].slot=choice->slot;
        saved.item[i].count=choice->range.index_count;
        memcpy(saved.item[i].world,w,sizeof identity111);
        unsigned pos=part_hash(d->mesh,d->submesh,w);
        while (previous_slot[pos]) pos=(pos+1)&1023;
        previous_slot[pos]=i+1;
        if (blocker_count && hidden_part(choice->x,choice->y,choice->z,
                sqrtf(choice->scale2)*s->sphere[3]+3.f+choice->z*.002f)) {
            /* Keep offsets identical to the preassigned spans. */
            if (split156 && choice->slot<1024 && !cache[choice->slot].mesh) cursor+=s->vertex_count;
            occluded++;
            continue;
        }
        if (choice->slot>=1024) {
            if (batches171) finish171();
            unsigned len=choice->range.index_count;
            float det=w[0]*(w[5]*w[10]-w[6]*w[9])-w[1]*(w[4]*w[10]-w[6]*w[8])
                      +w[2]*(w[4]*w[9]-w[5]*w[8]);
            bool one=(probe109 || cull114) && det>0 &&
                !(mat->flags&(OSK_MAT_TWO_SIDED|OSK_MAT_ALPHA_TEST|OSK_MAT_ALPHA_BLEND));
            memcpy(saved.item[i].scale,h->pos_scale,3*sizeof(float));
            memcpy(saved.item[i].bias,h->pos_bias,3*sizeof(float));
            batches[nb++]=(Batch){choice->key,choice->slot-1024,s->vertex_count,len,i+1,one,0,2048.f,true};
            lod_record(h,w,choice->scale2);
            base_tri+=s->index_count/3;
            lod_saved+=(s->index_count-len)/3;
            ni+=len;
            screen.mapped+=choice->key>=512;
            screen.cutouts+=(choice->key&256)!=0;
            calls++;
            continue;
        }
        CachedPart *c=cache+choice->slot;
        unsigned plant=(s->flags&PLANT138) && osk_synth_kind(h)==OSK_SYNTH_GRASS?(s->flags&63)+1:0;
        bool moved=moved96[i] && c->mesh;
        if (!moved && c->mesh) { nv=c->offset; screen.hits++; }
        else {
        u64 vertex144=model_stamp149();
        bool world_same=moved && !memcmp(c->world,w,sizeof c->world);
        /* Promote large moving parts once. PICA can apply their world matrix
           with the existing projection uniform on subsequent frames. */
        bool was_local=moved && c->local;
        c->local=was_local || (moved && !world_same && s->vertex_count>=128);
        bool positions=c->local?!was_local:!world_same;
        float sun[3];
        for (int k=0;k<3;k++)
            sun[k]=(w[k]*f->view.sun_dir[0]+w[k+4]*f->view.sun_dir[1]+w[k+8]*f->view.sun_dir[2])/127.f;
        bool light_same=moved && fabsf(c->light_sun[0]-sun[0])<.003f &&
            fabsf(c->light_sun[1]-sun[1])<.003f && fabsf(c->light_sun[2]-sun[2])<.003f;
        /* Promotion changes both the stride and the RGBA offset. The old
           colours cannot be reused in place even under identical light. */
        if ((compact130 || rgb168) && c->local && !was_local) light_same=false;
        nv=moved?c->offset:cursor;
        if (!moved) cursor+=s->vertex_count;
        c->vertices=s->vertex_count;
        if (moved) {
            transformed_parts++; transformed_vertices+=s->vertex_count;
            if (positions || !light_same) {
                model_fence149();
                if (nv<moved_first96) moved_first96=nv;
                if (nv+s->vertex_count>moved_last96) moved_last96=nv+s->vertex_count;
            }
        } else built_vertices+=s->vertex_count;
        c->mesh=d->mesh; c->sub=d->submesh; c->offset=nv;
        if (positions) {
            c->box=NULL;
            c->packet[0].count=c->packet[1].count=0;
        }
        memcpy(c->world,w,sizeof c->world);
        if (!moved || !light_same) {
            memcpy(c->sun,f->view.sun_dir,sizeof c->sun);
            memcpy(c->light_sun,sun,sizeof c->light_sun);
        }
        const u8 *src=base+h->vertex_offset+s->vertex_first*h->vertex_stride;
        if (plant) {
            /* Copy once into the fenced arena. Neither the chunk nor the
               frame's draw list must remain live while PICA reads it. */
            if (positions || !light_same)
            for (unsigned j=0;j<s->vertex_count;j+=4,src+=4*h->vertex_stride) {
                Plant138 point;
                memcpy(&point,src,sizeof point);
                float dot=0;
                for (int k=0;k<3;k++) dot+=point.up[k]*sun[k];
                float value=light95_model(dot,0)*(point.shade/255.f);
                float shade[4]={value,value,value,1.f};
                memcpy(b->v+nv+j,point.m,sizeof point.m);
                memcpy(b->v+nv+j+3,shade,sizeof shade);
            }
        } else if ((!split156 || moved) && (positions || !light_same))
        for (u32 j=0;j<s->vertex_count;j++,src+=h->vertex_stride) {
            WorldVertex96 *v=b->v+nv+j;
            const s16 *q=(const s16 *)src;
            Short112 *small=compact130 && c->local?(Short112 *)(void *)(b->v+nv)+j:NULL;
            if (positions && small) {
                memcpy(small->xyz,q,3*sizeof(s16));
                small->xyz[3]=1;
            } else if (positions) {
                float p[3];
                for (int k=0;k<3;k++) p[k]=q[k]*h->pos_scale[k]+h->pos_bias[k];
                if (c->local) memcpy(v->xyz,p,sizeof p);
                else for (int k=0;k<3;k++) {
                    const float *r=w+4*k;
                    v->xyz[k]=r[0]*p[0]+r[1]*p[1]+r[2]*p[2]+r[3];
                }
            }
            if (!light_same) {
                const s8 *normal=(const s8 *)(src+8);
                float dot=0;
                for (int k=0;k<3;k++) dot+=normal[k]*sun[k];
                // Approximate display-space lighting for gamma-encoded diffuse maps.
                float light=lighting135?light_model135(dot,src[11]):light95_model(dot,src[11]);
                u8 *rgba=small?small->rgba:v->rgba;
                for (int k=0;k<3;k++) rgba[k]=(u8)(src[16+k]*light+.5f);
                if (rgb168 && !c->local) apply168(rgba,sample168(v->xyz[0],v->xyz[1],v->xyz[2]));
                rgba[3]=(mat->flags&OSK_MAT_VERTEX_ALPHA)?src[19]:255;
            }
            if (!moved) {
                float uv[2];
                for (int k=0;k<2;k++)
                    uv[k]=model_uv(((const u16 *)src)[6+k])*mat->uv_scale[k]+mat->uv_offset[k];
                store169(b->uv,nv+j,uv[0],1.f-uv[1],c->scale169);
            }
        }
        model_split149(VERT144,&vertex144);
        }
        if (compact130 && c->local) {
            memcpy(saved.item[i].scale,h->pos_scale,3*sizeof(float));
            memcpy(saved.item[i].bias,h->pos_bias,3*sizeof(float));
            packed130+=s->vertex_count;
        }
        OskMeshLodRange range=choice->range;
        if (plant) {
            if (batches171) finish171();
            unsigned points=s->vertex_count/4;
            const OskMeshHeader *tpl=templates138[plant-1];
            unsigned start=tail[bank];
            memcpy(b->indices[bank]+start,(const u16 *)(base+h->index_offset)+s->index_first,points*sizeof(u16));
            tail[bank]+=points;
            batches[nb++]=(Batch){choice->key,nv,start,start+points,0,false,(u8)plant,1.f,false};
            ni+=points*tpl->index_count;
            base_tri+=points*(tpl->index_count/3);
            screen.mapped++; screen.cutouts++; calls++;
            continue;
        }
        base_tri+=s->index_count/3;
        lod_saved+=(s->index_count-range.index_count)/3;
        const u16 *idx=(const u16 *)(base+h->index_offset)+range.index_first;
        unsigned len=range.index_count;
        unsigned mask=choice->mask;
        if (!mask && len>=GROUP_INDICES*4) inside_parts++;
        /* Group boxes and occluder probes require world-space vertices. */
        bool clip=!c->local && !detail_only && mask && len>=GROUP_INDICES*4;
        if (clip && (!c->box || c->first!=range.index_first)) {
            unsigned need=(len+GROUP_INDICES-1)/GROUP_INDICES;
            if (!c->box || c->capacity<need) {
                if (box_cursor+need>BOX_CAP) clip=false;
                else { c->box=boxes+box_cursor; box_cursor+=need; c->capacity=need; }
            }
            if (clip) {
                c->first=range.index_first;
                build_boxes(c->box,b->v+nv,idx,len);
            }
        }
        Batch *g=nb?batches+nb-1:NULL;
        if (!g || g->plant || c->local || g->transform || g->key!=choice->key || nv<g->first || nv+s->vertex_count-g->first>65536 || g->uvScale!=c->scale169) {
            if (batches171) finish171();
            g=batches+nb++;
            *g=(Batch){choice->key,nv,tail[bank],tail[bank],c->local?i+1:0,probe109 || cull114,0,c->scale169,false};
        }
        /* Don't split mixed batches or change draw order. Mirrored transforms,
           foliage and cutouts keep the existing two-sided behaviour. */
        if (g->one_sided) {
            float det=w[0]*(w[5]*w[10]-w[6]*w[9])-w[1]*(w[4]*w[10]-w[6]*w[8])
                     +w[2]*(w[4]*w[9]-w[5]*w[8]);
            g->one_sided=det>0 && d->pass==OSK_PASS_OPAQUE &&
                !(mat->flags&(OSK_MAT_TWO_SIDED|OSK_MAT_ALPHA_TEST|OSK_MAT_ALPHA_BLEND));
        }
        unsigned delta=nv-g->first;
        // A contiguous range with no rebasing is already a ready-to-copy span.
        unsigned words=(len+64*GROUP_INDICES-1)/(64*GROUP_INDICES);
        bool cacheable=clip && words<=(batches171?WORDS171:1);
        u64 bits[WORDS171];
        if (!batches171 || words>WORDS171 || !words) words=1;
        if (cacheable) {
            unsigned groups=(len+GROUP_INDICES-1)/GROUP_INDICES;
            bool any=false;
            for (unsigned word=0;word<words;word++) {
                unsigned end=(word+1)*64;
                if (end>groups) end=groups;
                u64 visible=0;
                for (unsigned j=word*64;j<end;j++)
                    if (box_visible(c->box+j,mask)) visible|=1ULL<<(j%64);
                bits[word]=visible;
                any|=visible!=0;
            }
            if (batches171 && !any) {
                clip_saved+=len/3;
                if (g->start==g->end) nb--;
                continue;
            }
        } else {
            bits[0]=~0ULL;
            if (words>1) memset(bits+1,255,(words-1)*sizeof *bits);
        }
        Packet *packet=c->packet+bank;
        bool eligible=!clip || cacheable;
        unsigned before=tail[bank],prefix=g->end-g->start;
        bool match=eligible && match171(packet,bank,choice->slot,range.index_first,len,delta,bits,words);
        bool ready=match && (!prefix || packet->start==g->end);
        unsigned start,written;
        if (ready) {
            if (batches171) {
                runs171.prefix[runs171.count++]=packet;
                runs171.large+=words>1;
            }
            start=packet->start;
            written=packet->count;
            if (!prefix) g->start=start;
            packet_hits++;
            avoided+=written;
            clip_saved+=(len-written)/3;
        } else {
        packet_misses++;
        // A changed suffix must remain contiguous with its reused prefix.
        if (prefix && g->end!=before) {
            memcpy(b->indices[bank]+before,b->indices[bank]+g->start,prefix*sizeof(u16));
            if (batches171) relocate171(g->start,before);
            avoided-=prefix;
            g->start=before;
            before+=prefix;
        }
        if (batches171) runs171.count=0; /* appended in place, no relocation */
        unsigned ni=before;
        cacheable=(clip || delta) && len>=GROUP_INDICES && len<=(batches171?WORDS171:1)*64*GROUP_INDICES;
        // Banks are append-only until their generation changes. The other
        // bank may still be read by PICA; neither reader modifies its bytes.
        unsigned src_bank=match?bank:(bank^1);
        const Packet *src_packet=c->packet+src_bank;
        if (cacheable && (match || match171(src_packet,src_bank,choice->slot,range.index_first,len,delta,bits,words))) {
            unsigned copied=src_packet->count;
            memcpy(b->indices[bank]+ni,b->indices[src_bank]+src_packet->start,copied*sizeof(u16));
            ni+=copied;
            clip_saved+=(len-copied)/3;
            index_hits++;
            index_copied+=copied;
        } else {
        for (unsigned j=0;j<len;) {
            unsigned end=clip && j+GROUP_INDICES<len?j+GROUP_INDICES:len;
            unsigned group=j/GROUP_INDICES;
            if (clip && (cacheable?!(bits[group/64]&(1ULL<<(group%64))):!box_visible(c->box+group,mask))) {
                clip_saved+=(end-j)/3;
                j=end;
            } else {
                rebase_indices(b->indices[bank]+ni,idx+j,end-j,delta);
                ni+=end-j;
                j=end;
            }
        }
        if (cacheable) index_misses++;
        }
        start=before;
        written=ni-before;
        tail[bank]=ni;
        if (eligible) {
            *packet=(Packet){bits[0],range.index_first,len,delta,start,written,generation[bank]};
            if (words>1) save171(bank,choice->slot,bits,words);
        }
        }
        g->end=start+written;
        if (!written) { if (!prefix) nb--; continue; }
        if (!f->interior && d->world) lod_record(h,w,choice->scale2);
        ni+=written;
        if (!pipeline161 && !c->local && !detail_only && !f->interior && !(choice->key&256) &&
            d->pass==OSK_PASS_OPAQUE && choice->score>(choice->prior?(stable129?.0676f:.0576f):.04f) && probes<384)
            probe_faces(&f->view,b->v+g->first,b->indices[bank]+start,written);
        screen.mapped+=g->key>=512;
        screen.cutouts+=(g->key&256)!=0;
        calls++;
    }
    if (batches171) finish171();
    saved.nb=nb; saved.ni=ni; saved.calls=calls;
    saved.mapped=screen.mapped-mapped; saved.cutouts=screen.cutouts-cutouts;
    saved.base=base_tri-base0; saved.lod=lod_saved-lod0; saved.clip=clip_saved-clip0;
submit:
    model_split149(reuse?CACHE144:INDEX144,&mark144);
    job149.first=moved_first96;
    job149.last=moved_last96;
    job149.dirty=dirty;
    job149.writeStart=reuse?tail[bank]:write_start;
    screen.skipped+=job149.count-calls;
    if (job149.active) {
        if (!work156.count) LightEvent_Signal(&work156.ready);
        job149.finish=svcGetSystemTick();
    }
}
static void flush149(void) {
    u64 mark144=stamp144();
    ModelFrame *b=screen.models;
    unsigned moved_first96=job149.first,moved_last96=job149.last;
    unsigned dirty=job149.dirty,write_start=job149.writeStart;
    if (!acquired) prepared++;
    if (moved_last96>moved_first96)
        GSPGPU_FlushDataCache(b->v+moved_first96,(moved_last96-moved_first96)*sizeof b->v[0]);
    if (cursor>dirty) {
        GSPGPU_FlushDataCache(b->uv+dirty*stride169,(cursor-dirty)*stride169);
        GSPGPU_FlushDataCache(b->v+dirty,(cursor-dirty)*sizeof b->v[0]);
    }
    if (saved.calls) {
        if (tail[bank]>write_start)
            GSPGPU_FlushDataCache(b->indices[bank]+write_start,(tail[bank]-write_start)*sizeof(u16));
        screen.model_frames++;
        screen.parts+=saved.calls;
        screen.tris+=saved.ni/3;
    }
    split144(FLUSH144,&mark144);
}
static void join149(void) {
    if (!job149.active) return;
    u64 start=svcGetSystemTick();
    help156();
    ctr_geometry149_join();
    job149.active=false;
    assist172();
    u64 waited=svcGetSystemTick()-start;
    u64 wall=job149.finish-job149.start;
    stat149.jobs++;
    stat149.elapsed+=wall;
    stat149.blocked+=job149.blocked;
    stat149.fences+=!job149.needsFence;
    stat149.join+=waited;
    /* Time spent building before the game thread needed the result.
       Subtract all fence time for a conservative lower bound. */
    u64 stop=start<job149.finish?start:job149.finish;
    if (stop>job149.start+job149.blocked)
        stat149.overlap+=stop-job149.start-job149.blocked;
    flush149();
    profile.model+=svcGetSystemTick()-start;
}
static void submit_plants138(const C3D_Mtx *mvp) {
    unsigned last=0,total=0;
    ModelFrame *b=screen.models;
    for (unsigned i=0;i<saved.nb;i++) {
        const Batch *g=saved.batches+i;
        if (!g->plant) continue;
        if (!last) {
            C3D_BindProgram(&plantShader138);
            C3D_FVUnifMtx4x4(GPU_GEOMETRY_SHADER,0,mvp);
            C3D_AttrInfo *attrs=C3D_GetAttrInfo();
            AttrInfo_Init(attrs);
            for (int k=0;k<4;k++) AttrInfo_AddLoader(attrs,k,GPU_FLOAT,4);
            stats138.passes++;
        }
        if (last!=g->plant) {
            last=g->plant;
            const OskMeshHeader *tpl=templates138[last-1];
            const u8 *base=(const u8 *)tpl;
            const OskMaterial *mat=(const void *)(base+tpl->material_offset);
            C3D_BoolUnifSet(GPU_GEOMETRY_SHADER,0x68,tpl->vertex_count==12);
            for (unsigned j=0;j<tpl->vertex_count;j++) {
                const u8 *src=base+tpl->vertex_offset+j*tpl->vertex_stride;
                const s16 *q=(const void *)src;
                const u16 *uv=(const void *)(src+12);
                float p[3];
                for (unsigned k=0;k<3;k++) p[k]=q[k]*tpl->pos_scale[k]+tpl->pos_bias[k];
                C3D_FVUnifSet(GPU_GEOMETRY_SHADER,4+3*j,p[0],p[1],p[2],1.f);
                C3D_FVUnifSet(GPU_GEOMETRY_SHADER,5+3*j,model_uv(uv[0])*mat->uv_scale[0]+mat->uv_offset[0],
                              1.f-(model_uv(uv[1])*mat->uv_scale[1]+mat->uv_offset[1]),0,1);
                C3D_FVUnifSet(GPU_GEOMETRY_SHADER,6+3*j,src[16]/255.f,src[17]/255.f,src[18]/255.f,1.f);
            }
        }
        C3D_BufInfo *buf=C3D_GetBufInfo();
        BufInfo_Init(buf);
        if (BufInfo_Add(buf,b->v+g->first,64,4,0x3210)<0) continue;
        if (omit107!=NO_TEXTURE107) C3D_TexBind(0,&maps[g->key/512].tex);
        C3D_AlphaTest(true,GPU_GEQUAL,g->key&255);
        C3D_DrawElements(GPU_GEOMETRY_PRIM,g->end-g->start,C3D_UNSIGNED_SHORT,b->indices[bank]+g->start);
        total+=g->end-g->start;
        stats138.draws++;
        screen.batches++;
    }
    if (!last) return;
    stats138.submitted+=total;
    if (total>stats138.peakPoints) stats138.peakPoints=total;
    C3D_BindProgram(&screen.shader);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,mvp);
    C3D_BoolUnifSet(GPU_VERTEX_SHADER,screen.skinned,false);
    world_layout96(true);
}
static void submit_models(const C3D_Mtx *mvp,bool interior,bool foreground) {
    float scale=1;
    ModelFrame *b=screen.models;
    bool local=false,culling=false,early=false,overlay=false;
    DrawRun108 run={.tex=~0u,.state=~0u};
    // LAND already bound the same vertex format, shader and texture environment.
    for (unsigned i=0;i<saved.nb;i++) {
        Batch *g=saved.batches+i;
        if (g->plant) continue;
        if (foreground152 && !!(g->key&RIGID152)!=foreground) continue;
        unsigned nv=g->first;
        bool small=g->native || (compact130 && g->transform);
        if ((compact130 && small!=local) || scale!=g->uvScale) {
            attributes169(true,small,g->uvScale!=1.f);
            run.buf=NULL;
        }
        if (scale!=g->uvScale) {
            scale=g->uvScale;
            float decode=1.f/scale;
            C3D_FVUnifSet(GPU_VERTEX_SHADER,screen.decode,decode,decode,1,1);
            if (uv169) switches169++;
        }
        if (g->native) {
            C3D_BufInfo *buf=C3D_GetBufInfo();
            BufInfo_Init(buf);
            if (BufInfo_Add(buf,pool170+nv,16,3,0x210)<0) continue;
            run.buf=NULL;
        } else if (run.buf) advance108(&run,nv,2);
        else {
            C3D_BufInfo *buf=C3D_GetBufInfo();
            BufInfo_Init(buf);
            if (BufInfo_Add(buf,b->v+nv,small?sizeof(Short112):sizeof b->v[0],2,0x10)<0) continue;
            if (BufInfo_Add(buf,b->uv+nv*stride169,stride169,1,2)<0) continue;
            run.buf=buf;
            run.first=nv;
        }
        if (g->transform) {
            const float *w=saved.item[g->transform-1].world;
            C3D_Mtx model,clip;
            if (small) {
                const float *s=saved.item[g->transform-1].scale,*p=saved.item[g->transform-1].bias;
                for (int r=0;r<3;r++,w+=4)
                    model.r[r]=FVec4_New(w[0]*s[0],w[1]*s[1],w[2]*s[2],
                                         w[0]*p[0]+w[1]*p[1]+w[2]*p[2]+w[3]);
                if (!g->native) draws130++;
            } else for (int r=0;r<3;r++,w+=4) model.r[r]=FVec4_New(w[0],w[1],w[2],w[3]);
            model.r[3]=FVec4_New(0,0,0,1);
            Mtx_Multiply(&clip,mvp,&model);
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&clip);
        } else if (local) C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,mvp);
        local=g->transform!=0;
        unsigned texture=texture142(g->key&~RIGID152);
        if (run.tex!=texture) {
            run.tex=texture;
            if (omit107!=NO_TEXTURE107) C3D_TexBind(0,&maps[run.tex].tex);
        } else skipped_tex108++;
        if (run.state!=(g->key&511)) {
            run.state=g->key&511;
            C3D_AlphaTest((g->key&256)!=0,GPU_GEQUAL,g->key&255);
        } else skipped_state108++;
        bool back=!interior && (flags109&CULL109) && g->one_sided;
        if (back!=culling) C3D_CullFace(back?GPU_CULL_BACK_CCW:GPU_CULL_NONE);
        culling=back;
        if (back) work109.culled_batches++;
        /* Reversed depth, clear=0. Cutouts must run their alpha test before
         * changing coverage. Keep the normal depth comparison throughout. */
        bool opaque=depth111 && !(g->key&256);
        if (opaque!=early) C3D_EarlyDepthTest(opaque,GPU_EARLYDEPTH_GREATER,0);
        early=opaque;
        if (early) earlyDraws111++;
        if (g->key&DECAL142) {
            if (!overlay) {
                /* Reversed Z: move the depth comparison towards the camera
                   by ~0.1% of distance, leaving the wall's depth intact. */
                C3D_DepthMap(true,-1.f-1.f/1024.f,0.f);
                C3D_DepthTest(true,GPU_GEQUAL,GPU_WRITE_COLOR);
                overlay=true;
            }
            u64 key=maps[texture].key;
            if (interior) {
                decalDraws142++;
                dirtDraws142+=key==0x7fa5d23b753932f3ULL;
                wallDraws142+=key==0x409a293723ac9293ULL;
            } else exterior143++;
            snow143+=key==0x548b390de80c2957ULL || key==0x605376e934ecbf8fULL;
            rope143+=key==0x4bd03714b1dc0b4dULL;
        }
        if (g->native) {
            C3D_DrawElements(GPU_TRIANGLES,g->end,C3D_UNSIGNED_SHORT,pool170+nv+16*g->start);
            draws170++;
            indices170+=g->end;
        } else C3D_DrawElements(GPU_TRIANGLES,g->end-g->start,C3D_UNSIGNED_SHORT,b->indices[bank]+g->start);
        screen.batches++;
    }
    if (overlay) {
        C3D_DepthMap(true,-1.f,0.f);
        C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    }
    if (early) C3D_EarlyDepthTest(false,GPU_EARLYDEPTH_GREATER,0);
    if (culling) C3D_CullFace(GPU_CULL_NONE);
    if (local) C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,mvp);
    if (scale!=1.f) C3D_FVUnifSet(GPU_VERTEX_SHADER,screen.decode,1,1,1,1);
    if (scale!=1.f || (compact130 && local)) world_layout96(true);
    if (mode138 && !interior && !foreground) submit_plants138(mvp);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
}

static unsigned pairs152,parts152,rigid152;
static void drawHands152(const OskAppFrame *f,const C3D_Mtx *relative,const C3D_Mtx *mvp,bool extra) {
    if (!foreground152) return;
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    world_layout96(true);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,mvp);
    unsigned before=screen.batches;
    if (omit107!=NO_STATIC107) submit_models(mvp,f->interior,true);
    if (extra) rigid152+=screen.batches-before;
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,relative);
    DrawRun108 run={.tex=~0u,.state=~0u};
    for (unsigned j=0;j<handCount152;j++)
        if (skin_submit105(dyn_arena[dyn_bank],&dyn_skin[hands152[j]],&run) && extra) parts152++;
    if (extra) pairs152++;
    skin_layout96(false);
    world_layout96(false);
    C3D_TexEnvScale(env,C3D_RGB,GPU_TEVSCALE_1);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
}

// Copy into frame-local linear storage: the streamer may evict source cells on the next tick.
// Optional early submission, inspired by ponuno/WoW3DS render.cpp stage 6.3.
// Citro3D 1.7.1 embeds its GX queue first; never start an unrecognised queue.
extern gxCmdQueue_s __C3D_Context;
static bool early_gpu;
static unsigned kick_frames;
static u64 kick_ticks;
static unsigned remote_draws;
static u64 kick150_start(void) {
    gxCmdQueue_s *queue=&__C3D_Context;
    if (!queue->entries || !queue->callback || queue->maxEntries<16 ||
        queue->maxEntries>1024 || queue->numEntries+10>=queue->maxEntries) {
        early_gpu=kick150=false;
        return 0;
    }
    C3D_FrameSplit(GX_CMDLIST_FLUSH);
    gxCmdQueueRun(queue);
    kick_frames++;
    return svcGetSystemTick();
}
#include "exterior.h"
/* Called after the frame fence and LAND submission. Use the far depth
   range so a taller ridge cannot cover the near surface or nearby actors. */
static void draw_join131(unsigned n,const C3D_Mtx *view,float fov) {
    if (!n || !hz_points || !hz_colour.data) return;
    if (n!=lastCount131 || memcmp(last131,patches131,n*sizeof *last131)) {
        memcpy(last131,patches131,n*sizeof *last131);
        lastCount131=n;
        edges131=0;
        builds131++;
        for (unsigned i=0;i<n;i++) {
            const Patch131 *q=patches131+i;
            unsigned mask=exposed131(patches131,n,i);
            const OskTerrainHeader *h=(const void *)(uintptr_t)q->mesh;
            const u8 *src=(const u8 *)h+h->quad[q->quad].vertex_offset;
            for (unsigned side=0;side<4;side++) {
                float z[3];
                if (!(mask&(1u<<side)) || !ridge131(hz_points,q->x,q->y,side,z)) continue;
                if (edges131==MAX131) { overflow131++; continue; }
                for (unsigned j=0;j<EDGE131;j++) {
                    unsigned a=2*(edges131*EDGE131+j);
                    const s16 *raw=(const void *)(src+16*sample131(side,j));
                    WorldVertex96 *v=join131->v+a;
                    for (int k=0;k<3;k++) v->xyz[k]=raw[k]*h->pos_scale[k]+h->pos_bias[k];
                    memset(v->rgba,255,4);
                    v[1]=v[0];
                    v[1].xyz[2]=height131(z,j);
                    float u=((v->xyz[0]/HZ_GRID-HZ_X0)*2+.5f)/1024;
                    float t=1.f-((v->xyz[1]/HZ_GRID-HZ_Y0)*2+.5f)/1024;
                    join131->uv[a][0]=join131->uv[a+1][0]=u;
                    join131->uv[a][1]=join131->uv[a+1][1]=t;
                }
                edges131++;
            }
        }
        if (edges131) {
            unsigned nv=edges131*EDGE131*2;
            GSPGPU_FlushDataCache(join131->v,nv*sizeof join131->v[0]);
            GSPGPU_FlushDataCache(join131->uv,nv*sizeof join131->uv[0]);
        }
    }
    if (!edges131) return;
    C3D_BufInfo *buf=C3D_GetBufInfo();
    BufInfo_Init(buf);
    if (BufInfo_Add(buf,join131->v,sizeof(WorldVertex96),2,0x10)<0 ||
        BufInfo_Add(buf,join131->uv,8,1,2)<0) return;
    C3D_Mtx proj,clip;
    Mtx_PerspTilt(&proj,fov,C3D_AspectRatioTop,.5f,60000,false);
    Mtx_Multiply(&clip,&proj,view);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&clip);
    C3D_TexBind(0,&hz_colour);
    C3D_FogGasMode(GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    C3D_DrawElements(GPU_TRIANGLES,edges131*16*6,C3D_UNSIGNED_SHORT,join131->idx);
    C3D_FogGasMode(GPU_FOG,GPU_PLAIN_DENSITY,false);
    submitted131+=edges131;
}
static unsigned indoor_prefetched117;
/* Texture uploads are synchronous on CTR. Only speculate after visible
   materials, with space for a full 128x128 mip chain and no cache eviction. */
static void warm_room_maps117(unsigned extra) {
    if (linearSpaceFree()<3u*1024*1024 || resident_bytes+48*1024>map_budget110()) return;
    const OskWorldStats *ws=osk_world_stats();
    unsigned limit=reads+extra;
    if (limit>map_read_limit) limit=map_read_limit;
    for (unsigned i=0;i<ws->room_mesh_count && reads<limit;i++) {
        const u8 *base=(const void *)(uintptr_t)osk_res_mesh_gpu(ws->room_mesh[i]);
        const OskMeshHeader *h=(const void *)base;
        if (!h || h->magic!=OSK_MESH_MAGIC) continue;
        const OskMaterial *materials=(const void *)(base+h->material_offset);
        for (unsigned j=0;j<h->material_count && j<8 && reads<limit;j++) {
            u64 key=materials[j].diffuse_key;
            unsigned id=ctr_sky_map(key);
            if (!id || maps[id].tex.data) continue;
            if (resident_bytes+48*1024>map_budget110()) return;
            if (lookup_map_mode117(key,true)) indoor_prefetched117++;
        }
    }
}
/* During exterior loading only, consider published parts outside the
   current selection. Never keep a draw pointer across streamer updates. */
static void warm_outside157(const OskAppFrame *f,unsigned *next,unsigned *total) {
    unsigned count=f->draws.count;
    if (!count || *total>=48 || reads>=map_read_limit || linearSpaceFree()<5u*1024*1024) return;
    unsigned limit=reads+4;
    for (unsigned n=0;n<count && n<128 && *total<48 && reads<limit && reads<map_read_limit;n++) {
        if (*next>=count) *next=0;
        const OskDrawItem *d=f->draws.items+(*next)++;
        if (!d->mesh || d->lod || d->bones || d->particles ||
            (d->pass!=OSK_PASS_OPAQUE && d->pass!=OSK_PASS_ALPHA_TEST)) continue;
        const u8 *base=(const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h=(const void *)base;
        if (h->magic!=OSK_MESH_MAGIC || d->submesh>=h->submesh_count ||
            (h->vertex_format!=OSK_VF_STATIC && h->vertex_format!=OSK_VF_STATIC_NM)) continue;
        const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
        if (s->material>=h->material_count) continue;
        const OskMaterial *mat=(const OskMaterial *)(base+h->material_offset)+s->material;
        u64 key=mat->diffuse_key;
        unsigned id=ctr_sky_map(key);
        if (!id || maps[id].tex.data || maps[id].stamp==epoch) continue;
        if (resident_bytes+512*1024+48*1024>map_budget110() ||
            linearSpaceFree()<5u*1024*1024) break;
        u64 start=svcGetSystemTick();
        if (lookup_map_mode117(key,true)) {
            pending157[id]=1;
            bytes157+=map_size96(&maps[id].tex);
            warm157++;
            (*total)++;
        }
        readTicks157+=svcGetSystemTick()-start;
    }
}
#include "precip93.h"
static void acquire_frame(void) {
    if (acquired) return;
    u64 wait_start=svcGetSystemTick();
    bool warned=false;
    while (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) {
        if (!warned && svcGetSystemTick()-wait_start>3ULL*SYSCLOCK_ARM11) {
            OSK_LOGI("CTR91 GPU timeout after %u frames",screen.submitted);
            osk_log_flush();
            printf("GPU timeout frame %u. START exits\n",screen.submitted);
            gfxFlushBuffers();
            warned=true;
        }
        if (warned) {
            hidScanInput();
            if (hidKeysHeld()&KEY_START) svcExitProcess();
        }
        polls141++;
        svcSleepThread(shortPoll141?100000:500000);
    }
    if (screen.submitted && screen.submitted<=4) {
        OSK_LOGI("CTR91 GPU completed %u",screen.submitted);
        osk_log_flush();
    }
    wait_ticks+=svcGetSystemTick()-wait_start;
    acquired=true;
}
static bool land_visible96(const OskTerrainHeader *h,unsigned q) {
    // SW, SE, NW, NE; include the full cell height range.
    float x=h->grid_x*4096.f+(q&1)*2048.f;
    float y=h->grid_y*4096.f+(q>>1)*2048.f;
    ClipBox bounds={.corner={{x-1,y-1,h->z_min-1},{x+2049,y+2049,h->z_max+1}}};
    return box_visible(&bounds,31);
}
static unsigned land_diffuse96(const OskTerrainQuad *quad) {
    unsigned id=0;
    for (unsigned j=0;j<quad->layer_count && j<5 && !id;j++)
        id=lookup_map(quad->layer_keys[j]);
    return id;
}
static bool capture_pixels96(const char *path,u8 *pixels,u16 fw,u16 fh);
static void select168(u32 cell) {
    if (cell==cell168) return;
    bool old=rgb168!=NULL;
    free(rgb168);
    rgb168=NULL;
    cell168=cell;
    if (cell) {
        FILE *file=fopen("sdmc:/3ds/OpenSK/probes168.bin","rb");
        if (file) {
            rgb168=read168(file,cell);
            fclose(file);
            OSK_LOGI("CTR168 cell %08lx grid %u step %u",(unsigned long)cell,
                     rgb168?grid168.dims[0]*grid168.dims[1]*grid168.dims[2]:0,rgb168?grid168.step:0);
        }
    }
    if (old || rgb168) {
        saved.count=0;
        memset(previous_slot,0,sizeof previous_slot);
        for (unsigned i=0;i<1024;i++) cache[i].mesh=0;
    }
}
static bool land_draw(const OskAppFrame *f) {
    select168(f->interior?f->location_form:0);
    memset(&cost155,0,sizeof cost155);
    if (count181 && linearSpaceFree()<2560u*1024) release181(3u*1024*1024);
    if (land155 && !(screen.submitted%60)) {
        extern u32 __ctru_heap_size;
        unsigned need=(unsigned)mallinfo().uordblks+5u*1024*1024;
        if (need>__ctru_heap_size) {
            unsigned drop=(need-__ctru_heap_size+RAW155-1)/RAW155+8;
            trim178(drop>=slots178?0:slots178-drop);
            OSK_LOGI("CTR178 land55 remaining %u tiles",slots178);
        }
    }
    if (!screen.start) screen.start=osGetTime();
    ResidentCandidate visible[RESIDENT_ACTOR_SLOTS];
    unsigned visible_count=resident_skip || omit107==NO_SKIN107?0:resident_collect(f,visible);
    acquired=false;
    ++epoch; reads=0;
    if (omit107!=NO_PARTICLES107) precip93_prepare(f);
    bool wide=wide93_sync();
    unsigned parts=screen.parts;
    bool deferred118=false;
    u64 prep=svcGetSystemTick(),prior_wait=wait_ticks;
    float ty=tanf(f->view.fov_y*.5f),tx=ty*C3D_AspectRatioTop;
    clip_view(&f->view,tx,ty);
    {
        /* Permit a cold actor/FX set to finish before scenery streaming.
         * The 142-part cart needs 34 cold maps, including FACEGEN tint. */
        map_read_limit=40;
        u64 dyn_start=svcGetSystemTick();
        bool collecting=start_collect111(f,tx,ty);
        dyn_prepare(f,tx,ty);
        if (omit107==NO_SKIN107) dyn_skin_count=0;
        dyn_cost93.prepare+=svcGetSystemTick()-dyn_start-(wait_ticks-prior_wait);
        /* World streaming may fence the previous frame on its first write.
           Fill the independent actor bank before that can happen. */
        unsigned count=0;
        if (collecting) {
            u64 join144=stamp144();
            LightEvent_Wait(&worker109.done);
            split144(JOIN144,&join144);
            count=worker109.count;
            staticJobs111++;
        }
        begin172(skin172 && overlap118 && !level_probe95 && dyn_skin_count>=32 && ctr_anim148_ready());
        bool parallel=start_skin109(f);
        if (!parallel) work172.active=false;
        if (!parallel) skin_stage105(f);
        /* A busy FX/NPC frame must not starve the room's static surfaces.
           Reserve up to two additional reads within the existing cap. */
        map_read_limit=f->interior && reads>8 ? (reads<38?reads+2:40) : 10;
        if (omit107!=NO_STATIC107) {
            if (!collecting) count=collect111(f,tx,ty);
            prepare_models(f,ty,NULL,count);
        }
        deferred118=parallel && overlap118 && !level_probe95;
        if (parallel && !deferred118) {
            u64 join144=stamp144();
            LightEvent_Wait(&worker109.done);
            split144(SKINWAIT144,&join144);
            work109.jobs++;
            skinJobs111++;
        }
        if (f->interior && !reads && !(screen.room_frames%8)) warm_room_maps117(1);
    }
    profile.model+=svcGetSystemTick()-prep-(wait_ticks-prior_wait);
    acquire_frame();
    if (job149.active) LightEvent_Signal(&job149.fence);
    static unsigned capture151;
    static bool handsShot152;
    static u8 *real151;
    if (capture151) {
        u16 columns=fg151.wide?800:400;
        bool ok=capture_pixels96("sdmc:/fg151-real.bgr",real151,240,columns);
        ok&=capture_pixels96("sdmc:/fg151-extra.bgr",lcd151.image[capture151-1],240,columns);
        OSK_LOGI("CTR151 capture %u columns %u",ok,columns);
        capture151=0;
    }
    dyn_cost93.wait+=wait_ticks-prior_wait;
    /* Capture the actual transfer destination after its fence. Querying
     * the back buffer after a swap returns the preceding LSCR instead. */
    static u8 *first96;
    static u16 fw96,fh96;
    if (level_probe95 && screen.submitted==0)
        first96=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&fw96,&fh96);
    if (level_probe95 && screen.submitted==1 &&
        !capture_pixels96("sdmc:/skills95-first.bgr",first96,fw96,fh96)) {
        C3D_FrameEnd(0);
        return false;
    }
    if (adaptive93 && low_target) scale_scene=scale93_update(&scale93,gpu_previous_ms);
    bool low=scale_scene && low_target && (adaptive93 || !f->interior);
    if (!screen.submitted || menu93_low!=low || wide93_log_pending) {
        OSK_LOGI("CTR106 scene %ux%u -> %ux240 adaptive %u previous GPU %.2f ms",
                 low?320:400,low?192:240,wide?800:400,(unsigned)adaptive93,gpu_previous_ms);
        wide93_log_pending=false;
    }
    menu93_scene=low_target && wide93_blit;
    menu93_low=low;
    bool predict153=prepare151(f,wide,low);
    bool occupied153=predict153 && (lcd151.held&3)==3;
    fg151_indicator=fg151.enabled;
    handCount152=0;
    foreground152=fg151.valid && f->fp_count;
    menu93_direct=!wide && !low && !predict153 && !foreground152;
    C3D_RenderTarget *target=menu93_direct?screen.top:low_target;
    C3D_RenderTargetClear(target,C3D_CLEAR_ALL,0x93bad5ff,0);
    C3D_FrameDrawOn(target);
    if (wide || predict153 || foreground152) C3D_SetViewport(0,low?WIDE93_LOW_Y:WIDE93_FULL_Y,low?WIDE93_LOW_W:WIDE93_FULL_W,
                              low?WIDE93_LOW_H:WIDE93_FULL_H);
    else if (low) C3D_SetViewport(0,192,192,320);
    C3D_BindProgram(&screen.shader);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    // LAND diffuse alpha is not coverage. Keep the opaque and cutout passes
    // independent of the clear colour, as in the Riverwood renderer.
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_TexBind(0,&maps[0].tex);
    world_layout96(false);
    C3D_TexEnv *env=C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,GPU_TEXTURE0,0);
    C3D_TexEnvFunc(env,C3D_Both,GPU_MODULATE);
    C3D_Mtx projection,view,mvp;
    Mtx_PerspTilt(&projection,f->view.fov_y,C3D_AspectRatioTop,f->interior?4:12,24000,false);
    for (int i=0;i<4;i++) {
        const float *v=f->view.view+4*i;
        view.r[i]=FVec4_New(v[0],v[1],v[2],v[3]);
    }
    Mtx_Multiply(&mvp,&projection,&view);
    C3D_FogGasMode(GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    unsigned phase=screen.submitted+1;
    u64 mark155=svcGetSystemTick();
    if (!f->interior) exterior_draw(f,&view,&mvp);
    else join149();
    u64 kick=0;
    if (pipeline161 && kick150 && !f->interior && !level_probe95 && !gpu_probe107 &&
        !early_gpu && calls>0 && saved.ni>=30000) {
        kick=kick150_start();
        if (kick) early161++;
    }
    cost155.exterior=svcGetSystemTick()-mark155;
    mark155+=cost155.exterior;
    /* Bypass world texture reads including alpha coverage. Sky, distant
       horizon, HUD and the final upscale retain their own texture passes. */
    if (omit107==NO_TEXTURE107) {
        C3D_TexBind(0,NULL);
        C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,0,0);
        C3D_TexEnvFunc(env,C3D_Both,GPU_REPLACE);
    }
    if (!f->interior && phase<=7) {
        OSK_LOGI("CTR91 phase %u exterior",phase);
        osk_log_flush();
    }
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&mvp);
    if (!f->interior && f->view.env_valid && !f->view.under_water)
        daylight185(&f->view);
    world_attributes112(true,short112);
    const OskTerrainHeader *last112=NULL;
    const float *sun=f->view.sun_dir;
    static bool compressed109;
    if (compressed109!=!!(flags109&ETC109)) {
        reset_baked109();
        compressed109=!compressed109;
    }
    unsigned used109=0;
    if (depth111) C3D_EarlyDepthTest(true,GPU_EARLYDEPTH_GREATER,0);
    unsigned n=0;
    for (unsigned i=0;omit107!=NO_LAND107 && i<f->draws.count && n<LAND_QUADS;i++) {
        const OskDrawItem *d=f->draws.items+i;
        if (d->pass!=OSK_PASS_TERRAIN || d->submesh>=4 || !d->mesh) continue;
        const OskTerrainHeader *h=(const void *)(uintptr_t)d->mesh;
        if (h->magic!=OSK_TERRAIN_MAGIC || h->vertex_format!=OSK_VF_TERRAIN || h->index_count!=LAND_NI) continue;
        if (!land_visible96(h,d->submesh)) { land_rejected++; continue; }
        unsigned id=land_acquire(d->mesh,d->submesh);
        if (id==LAND_QUADS) break;
        LandTag *tag=land_cache+id;
        tag->stamp=epoch;
        LandBatch *b=short112?NULL:(LandBatch *)screen.buffer+id;
        ShortBatch112 *small=short112?(ShortBatch112 *)screen.buffer+id:NULL;
        float (*coords)[2]=small?small->uv:b->uv;
        const OskTerrainQuad *quad=h->quad+d->submesh;
        const u8 *src=(const u8 *)h+quad->vertex_offset;
        int slot=baked_ready?baked_texture96(land_slot(h->grid_x,h->grid_y,d->submesh)):-1;
        const float *s=h->pos_scale,*p=h->pos_bias;
        bool hit=tag->mesh==d->mesh && tag->quad==d->submesh && tag->baked==(slot>=0);
        for (int k=0;k<3 && hit;k++) hit=fabsf(tag->sun[k]-sun[k])<.003f;
        if (hit) land_hits++;
        else {
        tag->mesh=d->mesh; tag->quad=d->submesh;
        tag->baked=slot>=0;
        /* land55 stores a whole quadrant. Raw layers repeat every 512
           units (bake55.py). Keep UVs local for PICA precision. */
        const float uv_scale=tag->baked?1.f/2048.f:1.f/512.f;
        const float x0=h->grid_x*4096.f+(d->submesh&1)*2048.f;
        const float y0=h->grid_y*4096.f+(d->submesh>>1)*2048.f;
        memcpy(tag->sun,sun,sizeof tag->sun);
        land_builds++;
        if (!land_full96) {
            land_full96=coarse+LAND_NI;
            const u16 *original=(const u16 *)((const u8 *)h+h->index_offset);
            if (order112) grid112(land_full96,original);
            else memcpy(land_full96,original,LAND_NI*sizeof(u16));
            GSPGPU_FlushDataCache(land_full96,LAND_NI*sizeof(u16));
        }
        for (int j=0;j<LAND_NV;j++) {
            const u8 *raw=src+16*j;
            const s16 *xyz=(const s16 *)raw;
            const s8 *normal=(const s8 *)(raw+8);
            u8 *rgba=small?small->v[j].rgba:b->v[j].rgba;
            if (small) {
                memcpy(small->v[j].xyz,xyz,3*sizeof *xyz);
                small->v[j].xyz[3]=1;
            }
            float dot=0;
            for (int k=0;k<3;k++) {
                if (b) b->v[j].xyz[k]=xyz[k]*s[k]+p[k];
                dot+=normal[k]*sun[k]/127.f;
            }
            float light=light95_land(dot,raw[11]);
            light=light>1.f?1.f:light;
            for (int k=0;k<3;k++) rgba[k]=(u8)(raw[12+k]*light+.5f);
            rgba[3]=255;
            coords[j][0]=(xyz[0]*s[0]+(p[0]-x0))*uv_scale;
            coords[j][1]=1.f+(xyz[1]*s[1]+(p[1]-y0))*uv_scale;
        }
        if (small) GSPGPU_FlushDataCache(small,sizeof *small);
        else GSPGPU_FlushDataCache(b,sizeof *b);
        }
        unsigned fallback=0;
        if (slot<0) {
            fallback=land_diffuse96(quad);
            remote_draws++;
            if (compressed109 && fallback && maps[fallback].tex.width==128 && maps[fallback].tex.height==128) {
                for (unsigned j=0;j<64 && layers109[j];j++) if (layers109[j]==maps[fallback].key) {
                    slot=baked_texture96(120+j);
                    if (slot>=0) baked[slot].maxLevel=maps[fallback].tex.maxLevel;
                    break;
                }
            }
        }
        if (omit107!=NO_TEXTURE107) C3D_TexBind(0,slot>=0?baked+slot:&maps[fallback].tex);
        screen.textured+=slot>=0 || fallback!=0;
        const s16 *mid=(const s16 *)(src+144*16);
        float dx=mid[0]*s[0]+p[0]-f->view.cam_pos[0],dy=mid[1]*s[1]+p[1]-f->view.cam_pos[1];
        float range2=dx*dx+dy*dy;
        bool far_land=range2>2600.f*2600.f;
        bool horizon=!detail_only && range2>6000.f*6000.f;
        screen.lods+=far_land;
        distant_draws+=horizon;
        unsigned count=horizon?distant_count:far_land?coarse_count:LAND_NI;
        const u16 *indices=horizon?distant:far_land?coarse:land_full96;
        const void *verts=small?(const void *)small->v:(const void *)b->v,*uv=coords;
        if (small && h!=last112) {
            /* The OSKL coordinates are already signed shorts. Fold their
             * scale and bias into the transform once per terrain cell. */
            C3D_Mtx cell,clip;
            Mtx_Identity(&cell);
            cell.r[0].x=s[0]; cell.r[1].y=s[1]; cell.r[2].z=s[2];
            for (int k=0;k<3;k++) cell.r[k].w=p[k];
            Mtx_Multiply(&clip,&mvp,&cell);
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&clip);
            last112=h;
            matrixLoads112++;
        }
        if (compressed109 && slot>=0) work109.compressed++;
        if (b && (flags109&CLIP109) && !far_land && range2<1800.f*1800.f && used109<TILES109) {
            Tile109 *tile=tiles109+used109;
            unsigned clipped=clip_tile109(tile,b,indices,&work109.clipped,&work109.removed);
            if (clipped) {
                used109++;
                GSPGPU_FlushDataCache(tile,sizeof *tile);
                count=clipped; indices=tile->idx; verts=tile->v; uv=tile->uv;
            }
        }
        C3D_BufInfo *buf=C3D_GetBufInfo();
        BufInfo_Init(buf);
        if (BufInfo_Add(buf,verts,small?sizeof(Short112):sizeof(WorldVertex96),2,0x10)<0 ||
            BufInfo_Add(buf,uv,2*sizeof(float),1,2)<0) continue;
        C3D_DrawElements(GPU_TRIANGLES,count,C3D_UNSIGNED_SHORT,indices);
        if (small) shortDraws112++;
        if (order112 && indices==land_full96) orderedDraws112++;
        if (seams131) patches131[n]=(Patch131){2*h->grid_x+(int)(d->submesh&1),
            2*h->grid_y+(int)(d->submesh>>1),d->mesh,d->submesh};
        ++n;
    }
    if (short112) world_layout96(true);
    if (depth111) {
        earlyDraws111+=n;
        C3D_EarlyDepthTest(false,GPU_EARLYDEPTH_GREATER,0);
    }
    cost155.terrain=svcGetSystemTick()-mark155;
    mark155+=cost155.terrain;
    if (seams131 && !f->interior && omit107!=NO_HORIZON107 && omit107!=NO_TEXTURE107)
        draw_join131(n,&view,f->view.fov_y);
    cost155.seams=svcGetSystemTick()-mark155;
    if (early_gpu && n) kick=kick150_start();
    C3D_BindProgram(&screen.shader);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&mvp);
    u64 t0=svcGetSystemTick();
    unsigned first144=screen.batches;
    if (omit107!=NO_STATIC107) submit_models(&mvp,f->interior,false);
    tint185[0]=tint185[1]=tint185[2]=1.f;
    if (sample144) {
        ticks144[STATIC144]+=svcGetSystemTick()-t0;
        batches144=screen.batches-first144;
    }
    /* Submit a substantial opaque pass before waiting for skinning. The
       second list keeps the original ordering, transfers and final swap. */
    if (kick150 && !level_probe95 && screen.batches-first144>=32 &&
        saved.ni>=30000 && !gpu_probe107) {
        if (!kick) kick=kick150_start();
        else if (pipeline161 && !early_gpu) C3D_FrameSplit(GX_CMDLIST_FLUSH);
    }
    if (deferred118) {
        u64 begin118=svcGetSystemTick();
        assist172();
        LightEvent_Wait(&worker109.done);
        join172();
        u64 waited=svcGetSystemTick()-begin118;
        wait118+=waited;
        if (sample144) ticks144[SKINWAIT144]+=waited;
        work109.jobs++;
        skinJobs111++;
        late118++;
    }
    world_layout96(false);
    unsigned player0=dyn_body_parts,skins0=dyn_skin_parts,sprites0=dyn_sprites,calls0=dyn_calls;
    C3D_Mtx relative;
    for (int r=0;r<3;r++) view.r[r].w=0;
    Mtx_Multiply(&relative,&projection,&view);
    u64 dynamic144=stamp144();
    dyn_draw(f,false,&relative,&mvp,foreground152);
    split144(DYNAMIC144,&dynamic144);
    u64 t1=svcGetSystemTick();
    if (!resident_skip && omit107!=NO_SKIN107) residents_draw(f,visible,visible_count);
    profile.model+=t1-t0;
    profile.npc+=svcGetSystemTick()-t1;
    if (!f->interior) river_draw(f);
    dyn_draw(f,true,&relative,&mvp,foreground152);
    dyn_cost93.player+=dyn_body_parts-player0;
    dyn_cost93.others+=dyn_skin_parts-skins0-(dyn_body_parts-player0);
    dyn_cost93.sprites+=dyn_sprites-sprites0;
    if (dyn_sprites-sprites0>stats138.peakSprites) stats138.peakSprites=dyn_sprites-sprites0;
    dyn_cost93.draws+=dyn_calls-calls0;
    if (omit107!=NO_PARTICLES107) precip93_draw(f);
    mark155=svcGetSystemTick();
    cost155.actors=mark155-t1;
    unsigned extra151=predict153?reserve153():0;
    if (occupied153 && extra151 && extra151!=3) fg151.late++;
    if (extra151) {
        C3D_RenderTarget *out=wide?wide93_top:screen.top;
        world_layout96(false);
        scene151_blit(out,grid151->v,grid151->uv,grid151->idx,NX151*NY151*6);
        drawHands152(f,&relative,&mvp,true);
        aim83();
        C3D_FrameSplit(GX_CMDLIST_FLUSH);
        u32 dims=GX_BUFFER_DIM(240,wide?800:400);
        GX_DisplayTransfer(out->frameBuf.colorBuf,dims,(u32*)lcd151.image[extra151-1],
                           dims,WIDE93_TRANSFER_FLAGS);
        world_layout96(false);
        fg151.generated++;
        if (probe151 && (fg151.generated==8 ||
            (!handsShot152 && handCount152 && pairs152>=38 && output152))) {
            if (handCount152 && pairs152>=38) {
                handsShot152=true;
                OSK_LOGI("CTR152 capture %u(%u) hands %u",output152,fps93_value,handCount152);
            }
            capture151=extra151;
            real151=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,NULL,NULL);
        }
    }
    if (wide) {
        scene93_blit(wide93_top,low);
        wide93_frames++;
        if (low) scaled_frames++;
    } else if (predict153 || foreground152) {
        scene93_blit(screen.top,low);
        if (low) scaled_frames++;
    } else if (low) upscale();
    drawHands152(f,&relative,&mvp,false);
    foreground152=false;
    aim83();
    gpu_previous_ms=C3D_GetDrawingTime();
    profile.gpu+=gpu_previous_ms;
    if (kick) kick_ticks+=svcGetSystemTick()-kick;
    u64 submit_start=svcGetSystemTick();
    dialogue93_before_frame_end();
    float cmd_usage=C3D_GetCmdBufUsage();
    if (cmd_usage>skin_cmd_peak) skin_cmd_peak=cmd_usage;
    if (extra151) lcd151.submit=extra151;
    C3D_FrameEnd(GX_CMDLIST_FLUSH);
    submit_ticks=svcGetSystemTick()-submit_start;
    cost155.output=submit_start+submit_ticks-mark155;
    if (sample144) {
        ticks144[END144]=submit_ticks;
        ticks144[QUEUE144]=wait_ticks-prior_wait;
    }
    if (n) screen.frames++;
    screen.draws+=n;
    screen.empty+=!n && parts==screen.parts;
    screen.last_parts=screen.parts-parts;
    if (f->interior && f->transition==OSK_APP_TRANSITION_NONE) {
        screen.room_frames++;
        screen.room_empty+=!screen.last_parts;
        const OskWorldStats *ws=osk_world_stats();
        indoor_ahead117+=ws->room_ahead;
        indoor_seams117+=ws->room_close;
        indoor_wait117+=ws->room_waiting;
        if (screen.room_frames==1 || !(screen.room_frames%150))
            OSK_LOGI("CTR117 cell %08lx rooms %u/%u pending %u overflow %u | cumulative ahead %u seams %u missing structure %u budget %u maps %u prefetched %u",
                     (unsigned long)f->location_form,(unsigned)ws->rooms_visible,(unsigned)ws->rooms_total,
                     (unsigned)ws->refs_pending,(unsigned)ws->draws_overflow,indoor_ahead117,indoor_seams117,
                     indoor_wait117,indoor_budget117,indoor_maps117,indoor_prefetched117);
    }
    ++screen.submitted;
    if (!(screen.submitted%3)) {
        if (io158.evicted<32+2*io158.hits) ahead158(f);
        schedule158();
    }
    if (screen.submitted<=5 || screen.submitted==30) {
        OSK_LOGI("CTR91 GPU submitted %u land %u parts %u",screen.submitted,n,screen.last_parts);
        osk_log_flush();
    }
    if (screen.submitted==450 || screen.submitted%1000==0) {
        OSK_LOGI("CTR122 frames %u late %u bone hits %u sorted %u resident checks %u trigger hits %u misses %u",
                 screen.submitted,late118,reused119,sorted120,inspected121,range_hits122,range_misses122);
        OSK_LOGI("CTR91 render %u elapsed %lu ms land %u/%u models %u skipped %u empty %u free %lu KiB",
            screen.submitted,(unsigned long)(osGetTime()-screen.start),screen.textured,screen.draws,
            screen.parts,screen.skipped,screen.empty,(unsigned long)linearSpaceFree()/1024);
        OSK_LOGI("CTR93 wide frames %u fallback %u switches %u active %d requested %d",
                 wide93_frames,wide93_fallback_frames,wide93_switches,(int)wide93_active,(int)wide93_requested);
    }
    return true;
}
static bool land_capture(const char *path) {
    u16 fw=0,fh=0;
    u8 *pixels=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&fw,&fh);
    return capture_pixels96(path,pixels,fw,fh);
}
static bool capture_pixels96(const char *path,u8 *pixels,u16 fw,u16 fh) {
    if (!pixels || fw!=240 || (fh!=400 && fh!=800)) return false;
    unsigned width=fh,height=fw;
    GSPGPU_InvalidateDataCache(pixels,width*height*3);
    FILE *file=fopen(path,"wb");
    if (!file) return false;
    unsigned different=0;
    for (int y=(int)height-1;y>=0;y--) {
        static u8 row[800*3];
        for (unsigned x=0;x<width;x++) {
            const u8 *p=pixels+(x*fw+y)*3;
            memcpy(row+x*3,p,3);
            if (memcmp(p,pixels,3)) different++;
        }
        if (fwrite(row,1,width*3,file)!=width*3) { fclose(file); return false; }
    }
    OSK_LOGI("CTR91 PICA capture %s different %u %ux%u wide %d",path,different,width,height,(int)wide93_active);
    /* Only the opening blackout intentionally has no contrast. Its pixel
       values are checked by check_title123.py after the file is closed. */
    return fclose(file)==0 && (different>1000 || !strcmp(path,"sdmc:/title123-4.bgr"));
}
static void land_mark93(const char *step) {
    OSK_LOGI("CTR93 land exit %s",step);
    if (!home115_suspended) osk_log_flush();
}
static void land_shutdown(void) {
    cancel151();
    stop_worker109();
    land_mark93("begin");
    if (screen.top) home106_prepare(false);
    land_mark93("frame sync");
    fx95_shutdown();
    dyn_shutdown();
    precip93_shutdown();
    land_mark93("dynamic and weather");
    horizon_free();
    land_mark93("horizon");
    C3D_TexDelete(&clouds);
    C3D_TexDelete(&water_tex);
    linearFree(fx);
    residents_shutdown();
    land_mark93("backdrops and residents");
    if (baked_file) fclose(baked_file);
    OSK_LOGI("CTR181 land spare %u hits %u dropped %u",count181,hits181,drops181);
    release181(0);
    free(land155);
    land155=NULL;
    slots178=0;
    memset(pos178,0,sizeof pos178);
    if (tiles109) linearFree(tiles109);
    for (unsigned i=0;i<BAKED_LIMIT;i++) if (baked[i].data) C3D_TexDelete(baked+i);
    osk_file_close(&map_file);
    memset(loaded121,0,sizeof loaded121);
    while (map_count) if (maps[--map_count].tex.data) C3D_TexDelete(&maps[map_count].tex);
    land_mark93("textures and maps");
    wide93_shutdown();
    land_mark93("wide");
    if (low_target) C3D_RenderTargetDelete(low_target);
    if (low_tex.data) C3D_TexDelete(&low_tex);
    if (blit) linearFree(blit);
    if (reticle83) linearFree(reticle83);
    prompt93_free();
    subtitles96_free();
    hud95_free();
    title123_free();
    if (fps93) { linearFree(fps93); fps93=NULL; }
    C3D_RenderTargetDelete(screen.top);
    land_mark93("targets");
    shaderProgramFree(&screen.shader);
    if (plantBin138) {
        shaderProgramFree(&plantShader138);
        DVLB_Free(plantBin138);
        plantBin138=NULL;
    }
    DVLB_Free(screen.binary);
    land_mark93("shaders");
    linearFree(screen.buffer);
    if (join131) { linearFree(join131); join131=NULL; lastCount131=0; }
    linearFree(screen.models);
    if (pool170) { linearFree(pool170); pool170=NULL; reset170(); }
    linearFree(coarse);
    land_mark93("buffers");
    C3D_Fini();
    land_mark93("finished");
}
