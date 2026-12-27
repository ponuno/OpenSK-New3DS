#include <citro3d.h>
#include <osk/world.h>
#include <osk/mesh.h>
#include "light95.h"

// Test 93: live wide-top request (default off). Defined before play.h includes
// this header so settings can flip it at run time; see wide93.h.
bool wide93_requested=false;

extern u8 _binary_surface_shbin_start[],_binary_surface_shbin_end[];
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
    WorldVertex96 v[CAP]; float uv[CAP][2];
    union { u16 indices[2][MODEL_NI]; MapMesh93 paused_map; };
} ModelFrame;
_Static_assert(sizeof(MapMesh93)<=2*MODEL_NI*sizeof(u16),"map exceeds paused index storage");
static unsigned bank,wrap_waits,prepared;
static bool acquired;
static void acquire_frame(void);
static void dialogue93_before_frame_end(void);
static u64 wait_ticks;
static u64 submit_ticks;
static float gpu_previous_ms;
enum { MAX_MAPS=8192, MAP_HASH=16384 };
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
static u32 loaded121[MAX_MAPS/32];
static unsigned inspected121;
static unsigned victim121(bool fenced) {
    unsigned old=0;
    for (unsigned w=0;w<MAX_MAPS/32;w++) {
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
static unsigned lookup_map_mode117(u64 key,bool speculative) {
    unsigned id=map_hash[diffuse_slot(key)];
    if (!id) return 0;
    typeof(*maps) *m=maps+id;
    m->stamp=epoch;
    if (m->tex.data) return id;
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
        osk_file_read_at(&map_file,m->stream,w==m->w?t.data:raw96,bytes)!=bytes) {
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
            baked_stamp[i]=epoch;
            return i;
        }
        if (baked_stamp[i]!=epoch && (victim<0 || baked_stamp[i]<baked_stamp[victim])) victim=i;
    }
    if (victim<0) return -1;
    if (!baked_file) baked_file=fopen("sdmc:/3ds/OpenSK/land55.bin","rb");
    if (!baked_file) { read_errors++; return -1; }
    C3D_Tex *t=baked+victim;
    bool etc=(flags109&ETC109)!=0;
    if (key>=120 && !etc) return -1;
    if (!t->data && !C3D_TexInitMipmap(t,128,128,etc?GPU_ETC1:GPU_RGB565)) return -1;
    baked_key[victim]=0;
    if (etc) t->maxLevel=C3D_TexCalcMaxLevel(128,128);
    FILE *source=etc?etc_file109:baked_file;
    if (!source || (etc && map_size96(t)!=CHAIN109) ||
        fseek(source,etc?HEADER109+key*CHAIN109:baked_offset[key],SEEK_SET) ||
        fread(t->data,etc?CHAIN109:32768,1,source)!=1) {
        read_errors++;
        return -1;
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
typedef struct { WorldVertex96 v[LAND_NV]; float uv[LAND_NV][2]; } LandBatch;
#include "grid112.h"
typedef struct { Short112 v[LAND_NV]; float uv[LAND_NV][2]; } ShortBatch112;
static unsigned shortDraws112,orderedDraws112,matrixLoads112;
/* terrain_quad_indices() uses the same checkerboard for every OSKL quadrant. */
static u16 *land_full96;
typedef struct { u32 mesh,quad,stamp; float sun[3]; } LandTag;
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
    int matrix,color_scale,bones,skinned,four;
    unsigned frames,draws;
} screen;

/* PICA expands unsigned bytes to 0..255. Restore float colours before
 * submitting actors, effects, and the final screen-space passes. */
static void world_attributes112(bool packed,bool shorts) {
    C3D_AttrInfo *attrs=C3D_GetAttrInfo();
    AttrInfo_Init(attrs);
    AttrInfo_AddLoader(attrs,0,shorts?GPU_SHORT:GPU_FLOAT,shorts?4:3);
    AttrInfo_AddLoader(attrs,1,packed?GPU_UNSIGNED_BYTE:GPU_FLOAT,4);
    AttrInfo_AddLoader(attrs,2,GPU_FLOAT,2);
    float k=packed?1.f/255.f:1.f;
    C3D_FVUnifSet(GPU_VERTEX_SHADER,screen.color_scale,k,k,k,k);
}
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
        cfg[1].offset+=delta*2*sizeof(float);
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
static unsigned fps93_value;
/* One draw after the wide/upscale pass. Two banks keep the previous GPU
   submission immutable while the next one is prepared. */
typedef struct {
    /* At most two horizontal runs per 3-pixel row. */
    RwVertex v[6*121];
    float uv[6*121*2];
    unsigned value,n,src,dst;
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
        {7,4,6,4,4},{7,5,7,4,4},{7,4,7,1,7},{0,0,7,0,0},{4,2,1,2,4}
    };
    Fps93 *b=fps93+(screen.submitted&1);
    unsigned src=menu93_low?320:400,dst=gfxIsWide()?800:400;
    if (!b->n || b->value!=fps93_value || b->src!=src || b->dst!=dst) {
        b->src=src;
        b->dst=dst;
        b->value=fps93_value;
        b->n=0;
        fps93_rect(b,4,4,108,16,.045f);
        unsigned digits[]={b->value?b->value/10:13,b->value?b->value%10:13,10,11,12,
                           src/100,src/10%10,0,14,dst/100,0,0};
        for (int i=0;i<12;i++) for (int y=0;y<5;y++) {
            unsigned bits=glyph[digits[i]][y];
            for (int x=0;x<3;) {
                if (!(bits&(4>>x))) { x++; continue; }
                int first=x++;
                while (x<3 && (bits&(4>>x))) x++;
                fps93_rect(b,7+8*i+(i>=2?4:0)+(i>=5?4:0)+2*first,7+2*y,2*(x-first),2,1);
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
    screen.color_scale=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"colorScale");
    screen.bones=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"bones");
    screen.skinned=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"skinned");
    screen.four=shaderInstanceGetUniformLocation(screen.shader.vertexShader,"four");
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
    OSK_LOGI("CTR112 short %u strips %u LAND bytes %u",short112,order112,land_bytes112);
    screen.models=linearMemAlign(sizeof(ModelFrame),128);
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
    bool local;
    u32 mesh,sub,offset; float world[12],sun[3],light_sun[3]; ClipBox *box; u32 first,capacity;
} CachedPart;
static unsigned index_hits,index_misses,index_copied;
static bool packet_matches96(const Packet *p,unsigned slot,unsigned first,unsigned len,unsigned delta,u64 visible) {
    return p->count && p->generation==generation[slot] && p->first==first &&
           p->len==len && p->delta==delta && p->visible==visible;
}
static CachedPart cache[1024];
typedef struct { unsigned key,first,start,end,transform; bool one_sided; } Batch;
static struct {
    Batch batches[MODEL_PARTS];
    struct { u32 mesh,sub,key; float world[12]; } item[MODEL_PARTS];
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
static bool selected_last_frame(const OskDrawItem *d,const float *w) {
    if (!saved.count) return false;
    unsigned slot=part_hash(d->mesh,d->submesh,w);
    while (previous_slot[slot]) {
        unsigned i=previous_slot[slot]-1;
        if (saved.item[i].mesh==d->mesh && saved.item[i].sub==d->submesh &&
            !memcmp(saved.item[i].world,w,sizeof saved.item[i].world)) return true;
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
    acquire_frame();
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
    // Fragmented fallback. Ascending moves cannot clobber later sources.
    for (unsigned i=0;i<1024;i++) if (cache[i].pinned!=epoch) cache[i].mesh=0;
    wrap_waits++;
    arena_end=CAP;
    cursor=box_cursor=0;
    for (unsigned i=0;i<n;i++) {
        CachedPart *c=live[i];
        if (cursor!=c->offset) {
            memmove(b->v+cursor,b->v+c->offset,c->vertices*sizeof b->v[0]);
            memmove(b->uv+cursor,b->uv+c->offset,c->vertices*sizeof b->uv[0]);
        }
        c->offset=cursor;
        cursor+=c->vertices;
        c->box=NULL;
        // Packet offsets are in the index bank; reuse still checks vertex delta.
    }
    retained_vertices+=cursor;
    return 0;
}
static void invalidate_mesh(u32 mesh) {
    skin_forget93(mesh);
    saved.count=0;
    for (unsigned i=0;i<LAND_QUADS;i++) if (land_cache[i].mesh==mesh) land_cache[i].mesh=0;
    for (unsigned i=0;i<1024;i++) if (cache[i].mesh==mesh) cache[i].mesh=0;
}
static unsigned sorted120;
// Stable typed merge: no indirect comparator or byte-wise swaps on ARM11.
static inline __attribute__((always_inline)) void order_parts(ModelChoice **a,unsigned n,bool material) {
    static ModelChoice *tmp[2048];
    ModelChoice **src=a,**dst=tmp;
    /* A material key is 13 texture bits and 9 coverage bits. Keep equal
       materials in projected-area order, including across moving cameras. */
    if (sort120 && material && n>=128) {
        _Static_assert(MAX_MAPS<=8192,"material key width");
        for (unsigned shift=0;shift<22;shift+=8) {
            u16 offsets[256]={0};
            for (unsigned i=0;i<n;i++) offsets[(src[i]->key>>shift)&255]++;
            unsigned sum=0;
            for (unsigned i=0;i<256;i++) {
                unsigned length=offsets[i];
                offsets[i]=sum;
                sum+=length;
            }
            for (unsigned i=0;i<n;i++) dst[offsets[(src[i]->key>>shift)&255]++]=src[i];
            ModelChoice **swap=src; src=dst; dst=swap;
        }
        memcpy(a,src,n*sizeof *a);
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
        bool prior=selected_last_frame(d,d->world?d->world:identity111);
        // A newcomer needs ~20% more projected radius to displace an
        // existing instance. Never bypass frustum or depth rejection.
        float score=radius2/dist2*(prior?1.44f:1.f);
        /* Large nearby opaque pieces first when a room exceeds the index
           budget. Size is a proxy; the draw list has no wall/floor tag. */
        if (f->interior && d->pass==OSK_PASS_OPAQUE && radius2>=160.f*160.f &&
            dist2<=radius2*2.f+2.f*640.f*640.f) score*=2.f;
        records[count]=(ModelChoice){d,score,0,mask,dist2,scale2,x,y,depth,0,prior,{0}};
        choices[count]=records+count;
        count++;
    }
    order_parts(choices,count,false);
    return count;
}
static void prepare_models(const OskAppFrame *f,float ty,Preload96 *preload,unsigned count) {
    unsigned nv=0,ni=0,calls=0;
    ModelFrame *b=screen.models;
    ModelChoice **choices=modelChoices111;
    unsigned moved_first96=CAP,moved_last96=0;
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
        part->range=detail_range(h,s,d,part->dist2,part->scale2,120.f/ty,f->interior);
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
        unsigned tex=lookup_map(mat->diffuse_key);
        if (!preload && f->interior && mat->diffuse_key && !tex) indoor_maps117++;
        if (preload && mat->diffuse_key && !tex) {
            if (ctr_sky_map(mat->diffuse_key)) preload->unloaded++;
            else preload->unindexed++;
        }
        bool cut=mat->flags&OSK_MAT_ALPHA_TEST;
        if (cut && !tex) { if (!preload) alpha_skips++; continue; }
        if (!preload) kept_parts+=choices[i]->prior;
        choices[selected]=choices[i];
        choices[selected++]->key=tex*512+(cut?256+mat->alpha_ref:0);
        nv+=s->vertex_count;
        ni+=part->range.index_count;
    }
    if (preload) { preload->parts=selected; return; }
    order_parts(choices,selected,true);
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
    static bool moved96[MODEL_PARTS];
    for (unsigned i=0;i<selected;i++) {
        const OskDrawItem *d=choices[i]->item;
        bool moved=false;
        unsigned slot=claim_part(d,d->world?d->world:identity111,f->view.sun_dir,&moved);
        choices[i]->slot=slot;
        moved96[i]=moved;
        if (!cache[slot].mesh) {
            const u8 *base=(const void *)(uintptr_t)d->mesh;
            const OskMeshHeader *h=(const void *)base;
            need_vertices+=((const OskSubmesh *)(base+h->submesh_offset))[d->submesh].vertex_count;
        }
    }
    dirty=reserve_vertices(b,need_vertices);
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
        memcpy(saved.item[i].world,w,sizeof identity111);
        unsigned pos=part_hash(d->mesh,d->submesh,w);
        while (previous_slot[pos]) pos=(pos+1)&1023;
        previous_slot[pos]=i+1;
        if (blocker_count && hidden_part(choice->x,choice->y,choice->z,
                sqrtf(choice->scale2)*s->sphere[3]+3.f+choice->z*.002f)) {
            occluded++;
            continue;
        }
        CachedPart *c=cache+choice->slot;
        bool moved=moved96[i] && c->mesh;
        if (!moved && c->mesh) { nv=c->offset; screen.hits++; }
        else {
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
        nv=moved?c->offset:cursor;
        if (!moved) cursor+=s->vertex_count;
        c->vertices=s->vertex_count;
        if (moved) {
            transformed_parts++; transformed_vertices+=s->vertex_count;
            if (positions || !light_same) {
                acquire_frame();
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
        if (positions || !light_same)
        for (u32 j=0;j<s->vertex_count;j++,src+=h->vertex_stride) {
            WorldVertex96 *v=b->v+nv+j;
            const s16 *q=(const s16 *)src;
            if (positions) {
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
                float light=light95_model(dot,src[11]);
                for (int k=0;k<3;k++) v->rgba[k]=(u8)(src[16+k]*light+.5f);
                v->rgba[3]=(mat->flags&OSK_MAT_VERTEX_ALPHA)?src[19]:255;
            }
            if (!moved) {
                for (int k=0;k<2;k++)
                    b->uv[nv+j][k]=model_uv(((const u16 *)src)[6+k])*mat->uv_scale[k]+mat->uv_offset[k];
                b->uv[nv+j][1]=1.f-b->uv[nv+j][1];
            }
        }
        }
        OskMeshLodRange range=choice->range;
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
        if (!g || c->local || g->transform || g->key!=choice->key || nv<g->first || nv+s->vertex_count-g->first>65536) {
            g=batches+nb++;
            *g=(Batch){choice->key,nv,tail[bank],tail[bank],c->local?i+1:0,probe109 || cull114};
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
        bool cacheable=clip && len<=64*GROUP_INDICES;
        u64 visible=0;
        if (cacheable && clip) {
            for (unsigned j=0;j*GROUP_INDICES<len;j++)
                if (box_visible(c->box+j,mask)) visible|=1ULL<<j;
        } else visible=~0ULL;
        Packet *packet=c->packet+bank;
        bool eligible=!clip || cacheable;
        unsigned before=tail[bank],prefix=g->end-g->start;
        bool match=eligible && packet_matches96(packet,bank,range.index_first,len,delta,visible);
        bool ready=match && (!prefix || packet->start==g->end);
        unsigned start,written;
        if (ready) {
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
            avoided-=prefix;
            g->start=before;
            before+=prefix;
        }
        unsigned ni=before;
        cacheable=(clip || delta) && len>=GROUP_INDICES && len<=64*GROUP_INDICES;
        // Banks are append-only until their generation changes. The other
        // bank may still be read by PICA; neither reader modifies its bytes.
        unsigned src_bank=match?bank:(bank^1);
        const Packet *src_packet=c->packet+src_bank;
        if (cacheable && (match || packet_matches96(src_packet,src_bank,range.index_first,len,delta,visible))) {
            unsigned copied=src_packet->count;
            memcpy(b->indices[bank]+ni,b->indices[src_bank]+src_packet->start,copied*sizeof(u16));
            ni+=copied;
            clip_saved+=(len-copied)/3;
            index_hits++;
            index_copied+=copied;
        } else {
        for (unsigned j=0;j<len;) {
            unsigned end=clip && j+GROUP_INDICES<len?j+GROUP_INDICES:len;
            if (clip && (cacheable?!(visible&(1ULL<<(j/GROUP_INDICES))):!box_visible(c->box+j/GROUP_INDICES,mask))) {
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
        if (eligible) *packet=(Packet){visible,range.index_first,len,delta,start,written,generation[bank]};
        }
        g->end=start+written;
        if (!written) { if (!prefix) nb--; continue; }
        if (!f->interior && d->world) lod_record(h,w,choice->scale2);
        ni+=written;
        if (!c->local && !detail_only && !f->interior && !(choice->key&256) &&
            d->pass==OSK_PASS_OPAQUE && choice->score>(choice->prior?.0576f:.04f) && probes<384)
            probe_faces(&f->view,b->v+g->first,b->indices[bank]+start,written);
        screen.mapped+=g->key>=512;
        screen.cutouts+=(g->key&256)!=0;
        calls++;
    }
    saved.nb=nb; saved.ni=ni; saved.calls=calls;
    saved.mapped=screen.mapped-mapped; saved.cutouts=screen.cutouts-cutouts;
    saved.base=base_tri-base0; saved.lod=lod_saved-lod0; saved.clip=clip_saved-clip0;
submit:
    if (!acquired) prepared++;
    screen.skipped+=count-calls;
    if (moved_last96>moved_first96)
        GSPGPU_FlushDataCache(b->v+moved_first96,(moved_last96-moved_first96)*sizeof b->v[0]);
    if (cursor>dirty) {
        GSPGPU_FlushDataCache(b->uv+dirty,(cursor-dirty)*sizeof b->uv[0]);
        GSPGPU_FlushDataCache(b->v+dirty,(cursor-dirty)*sizeof b->v[0]);
    }
    if (calls) {
        if (!reuse && tail[bank]>write_start)
            GSPGPU_FlushDataCache(b->indices[bank]+write_start,(tail[bank]-write_start)*sizeof(u16));
        screen.model_frames++;
        screen.parts+=calls;
        screen.tris+=ni/3;
    }
}
static void submit_models(const C3D_Mtx *mvp,bool interior) {
    ModelFrame *b=screen.models;
    bool local=false,culling=false,early=false;
    DrawRun108 run={.tex=~0u,.state=~0u};
    // LAND already bound the same vertex format, shader and texture environment.
    for (unsigned i=0;i<saved.nb;i++) {
        Batch *g=saved.batches+i;
        unsigned nv=g->first;
        if (run.buf) advance108(&run,nv,2);
        else {
            C3D_BufInfo *buf=C3D_GetBufInfo();
            BufInfo_Init(buf);
            if (BufInfo_Add(buf,b->v+nv,sizeof b->v[0],2,0x10)<0) continue;
            if (BufInfo_Add(buf,b->uv+nv,2*sizeof(float),1,2)<0) continue;
            run.buf=buf;
            run.first=nv;
        }
        if (g->transform) {
            const float *w=saved.item[g->transform-1].world;
            C3D_Mtx model,clip;
            for (int r=0;r<3;r++,w+=4) model.r[r]=FVec4_New(w[0],w[1],w[2],w[3]);
            model.r[3]=FVec4_New(0,0,0,1);
            Mtx_Multiply(&clip,mvp,&model);
            C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&clip);
        } else if (local) C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,mvp);
        local=g->transform!=0;
        if (run.tex!=g->key/512) {
            run.tex=g->key/512;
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
        C3D_DrawElements(GPU_TRIANGLES,g->end-g->start,C3D_UNSIGNED_SHORT,b->indices[bank]+g->start);
        screen.batches++;
    }
    if (early) C3D_EarlyDepthTest(false,GPU_EARLYDEPTH_GREATER,0);
    if (culling) C3D_CullFace(GPU_CULL_NONE);
    if (local) C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,mvp);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
}

// Copy into frame-local linear storage: the streamer may evict source cells on the next tick.
// Optional early submission, inspired by ponuno/WoW3DS render.cpp stage 6.3.
// Citro3D 1.7.1 embeds its GX queue first; never start an unrecognised queue.
extern gxCmdQueue_s __C3D_Context;
static bool early_gpu;
static unsigned kick_frames;
static u64 kick_ticks;
static unsigned remote_draws;
static struct { u64 app,render,model,npc; float gpu; unsigned n; } profile;
#include "exterior.h"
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
        svcSleepThread(500000);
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
static bool level_probe95;
static bool capture_pixels96(const char *path,u8 *pixels,u16 fw,u16 fh);
static bool land_draw(const OskAppFrame *f) {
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
            LightEvent_Wait(&worker109.done);
            count=worker109.count;
            staticJobs111++;
        }
        bool parallel=start_skin109(f);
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
            LightEvent_Wait(&worker109.done);
            work109.jobs++;
            skinJobs111++;
        }
        if (f->interior && !reads && !(screen.room_frames%8)) warm_room_maps117(1);
    }
    profile.model+=svcGetSystemTick()-prep-(wait_ticks-prior_wait);
    acquire_frame();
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
    menu93_direct=!wide && !low;
    C3D_RenderTarget *target=wide?low_target:low?low_target:screen.top;
    C3D_RenderTargetClear(target,C3D_CLEAR_ALL,0x93bad5ff,0);
    C3D_FrameDrawOn(target);
    if (wide) C3D_SetViewport(0,low?WIDE93_LOW_Y:WIDE93_FULL_Y,low?WIDE93_LOW_W:WIDE93_FULL_W,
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
    if (!f->interior) exterior_draw(f,&view,&mvp);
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
        bool hit=tag->mesh==d->mesh && tag->quad==d->submesh;
        for (int k=0;k<3 && hit;k++) hit=fabsf(tag->sun[k]-sun[k])<.003f;
        if (hit) land_hits++;
        else {
        tag->mesh=d->mesh; tag->quad=d->submesh;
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
            coords[j][0]=(xyz[0]*s[0]+p[0])/2048;
            coords[j][1]=1.f+(xyz[1]*s[1]+p[1])/2048;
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
        ++n;
    }
    if (short112) world_layout96(true);
    if (depth111) {
        earlyDraws111+=n;
        C3D_EarlyDepthTest(false,GPU_EARLYDEPTH_GREATER,0);
    }
    u64 kick=0;
    if (early_gpu && n) {
        gxCmdQueue_s *queue=&__C3D_Context;
        if (queue->entries && queue->callback && queue->maxEntries>=16 &&
            queue->maxEntries<=1024 && queue->numEntries+8<queue->maxEntries) {
            // Textures and coarse indices were flushed on upload. Flush the
            // finalized command stream too, before GX can read it.
            C3D_FrameSplit(GX_CMDLIST_FLUSH);
            gxCmdQueueRun(queue);
            kick=svcGetSystemTick();
            kick_frames++;
        } else early_gpu=false;
    }
    C3D_BindProgram(&screen.shader);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,screen.matrix,&mvp);
    u64 t0=svcGetSystemTick();
    if (omit107!=NO_STATIC107) submit_models(&mvp,f->interior);
    if (deferred118) {
        u64 begin118=svcGetSystemTick();
        LightEvent_Wait(&worker109.done);
        wait118+=svcGetSystemTick()-begin118;
        work109.jobs++;
        skinJobs111++;
        late118++;
    }
    world_layout96(false);
    unsigned player0=dyn_body_parts,skins0=dyn_skin_parts,sprites0=dyn_sprites,calls0=dyn_calls;
    C3D_Mtx relative;
    for (int r=0;r<3;r++) view.r[r].w=0;
    Mtx_Multiply(&relative,&projection,&view);
    dyn_draw(f,false,&relative,&mvp);
    u64 t1=svcGetSystemTick();
    if (!resident_skip && omit107!=NO_SKIN107) residents_draw(f,visible,visible_count);
    profile.model+=t1-t0;
    profile.npc+=svcGetSystemTick()-t1;
    if (!f->interior) river_draw(f);
    dyn_draw(f,true,&relative,&mvp);
    dyn_cost93.player+=dyn_body_parts-player0;
    dyn_cost93.others+=dyn_skin_parts-skins0-(dyn_body_parts-player0);
    dyn_cost93.sprites+=dyn_sprites-sprites0;
    dyn_cost93.draws+=dyn_calls-calls0;
    if (omit107!=NO_PARTICLES107) precip93_draw(f);
    if (wide) {
        scene93_blit(wide93_top,low);
        wide93_frames++;
        if (low) scaled_frames++;
    } else if (low) upscale();
    aim83();
    gpu_previous_ms=C3D_GetDrawingTime();
    profile.gpu+=gpu_previous_ms;
    if (kick) kick_ticks+=svcGetSystemTick()-kick;
    u64 submit_start=svcGetSystemTick();
    dialogue93_before_frame_end();
    float cmd_usage=C3D_GetCmdBufUsage();
    if (cmd_usage>skin_cmd_peak) skin_cmd_peak=cmd_usage;
    C3D_FrameEnd(GX_CMDLIST_FLUSH);
    submit_ticks=svcGetSystemTick()-submit_start;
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
    DVLB_Free(screen.binary);
    land_mark93("shaders");
    linearFree(screen.buffer);
    linearFree(screen.models);
    linearFree(coarse);
    land_mark93("buffers");
    C3D_Fini();
    land_mark93("finished");
}
