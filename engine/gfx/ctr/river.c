#include <3ds.h>
#include <citro3d.h>
#include <lz4.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "walk.h"
#include "physics.h"
#include "npc.h"
#include "talk.h"
#include "talk_eval.h"
#include "journal.h"
#include "journal_eval.h"
#include "anim/anim.h"
#include "cluster.h"

extern const uint16_t g_font_atlas_w, g_font_atlas_h;
extern const uint8_t g_font_cell_w, g_font_cell_h;
extern const uint8_t g_font_adv[256];
extern const uint8_t g_font_4bpp[32768];
static u8 *room_mesh;
static RwRange room_range;
static ClusterCache room_clusters;
static char current_room[16];
static int active_door=-1;
static const char *data_root="sdmc:/3ds/Riverwood10/";

// Townsfolk: CPU-skinned meshes driven by OSKS/OSKA idle and walk clips.
typedef struct {
    const NpcModel *desc;
    const NpcPalette *palette;
    const NpcBatch *batches;
    const NpcVert *verts;
    const float *uvs;
    const uint16_t *indices;
} NpcView;
static u8 *npc_data;
static size_t npc_size;
static NpcView npc_views[RW_NPC_MAX];
static C3D_Tex npc_maps[RW_NPC_MAPS];
static u32 npc_map_count;
static u32 npc_model_count;
static bool npc_ok;
static OskAnimSkeleton npc_skels[RW_NPC_RIGS];
static OskAnimClip npc_idles[RW_NPC_RIGS], npc_walks[RW_NPC_RIGS];
static u32 npc_rig_count;
static RwVertex *npc_scratch;
static size_t npc_scratch_count;
static void unload_npcs(void);

extern u8 _binary_world_shbin_start[], _binary_world_shbin_end[];
extern u8 _binary_surface_shbin_start[], _binary_surface_shbin_end[];
extern u8 _binary_cards_shbin_start[], _binary_cards_shbin_end[];
extern u8 _binary_startup_shbin_start[], _binary_startup_shbin_end[];

typedef struct {
    shaderProgram_s program;
    DVLB_s *shader;
    int matrix;
    bool initialized;
} Program;
typedef struct {
    u8 *data;
    int page;
    u32 loaded;
    ClusterCache clusters;
} Slot;
typedef struct {
    C3D_FVec eye, forward, right, up;
    C3D_Mtx matrix;
} Camera;

static Program solid, mapped, surface, cards, *active;
static Program refine;
static C3D_Tex tex[RW_TEXTURES];
static C3D_RenderTarget *top;
static C3D_FogLut fog;
static RwHeader pack;
static int16_t (*floor_map)[RW_W], (*warm_floor)[RW_W];
static FILE *file;
static bool mounted;
static Slot slots[RW_SLOTS];
static u8 *land[RW_PAGES], *low[RW_PAGES];
static int target_pages[RW_SLOTS], resident, swaps, calls, triangles;
static bool have_water, ripples=true, use_maps=true, mist=true;
static bool basic_video,fx_video;
static bool solitude;
static unsigned city_view;
static unsigned city_detail=2,city_fast,city_slow;
static const float near_z=12, far_z=60000;
static bool failed_page[RW_PAGES];
static int reading=-1;
float rw_origin_x=4*4096.f, rw_origin_y=-13*4096.f;
static RwRegionsHeader reg_header;
static u8 *reg_buf;
static RwRegionEntry *reg_entries;
static RwDoor *reg_doors;
static int *reg_grid;
static int river_region=-1;
static int cur_region=-1;
static bool env_built;

static u64 boot_time;
static void record(const char *msg, bool reset) {
#ifdef RW_CAPTURE
    FILE *log=fopen("sdmc:/Riverwood-capture.txt",reset ? "w":"a");
#else
    const char *path=basic_video?"sdmc:/Riverwood-basic.txt":
                     fx_video?"sdmc:/Riverwood-fx.txt":"sdmc:/Riverwood-boot.txt";
    FILE *log=fopen(path,reset ? "w":"a");
#endif
    if (log) {
        fprintf(log,"%s | %llu ms | %lu KiB linear free\n",msg,
                (unsigned long long)(osGetTime()-boot_time),(unsigned long)(linearSpaceFree()/1024));
        fclose(log);
    }
}
static void status(const char *msg) {
    puts(msg);
    gfxFlushBuffers();
    record(msg,false);
}
static bool init_program(Program *p, u8 *start, u8 *end) {
    p->shader=DVLB_ParseFile((u32 *)start,end-start);
    if (!p->shader || R_FAILED(shaderProgramInit(&p->program))) return false;
    p->initialized=true;
    if (R_FAILED(shaderProgramSetVsh(&p->program,&p->shader->DVLE[0]))) return false;
    p->matrix=shaderInstanceGetUniformLocation(p->program.vertexShader,"projection");
    return p->matrix>=0;
}

static void bind_program(Program *p, const C3D_Mtx *matrix) {
    if (active!=p) {
        active=p;
        C3D_BindProgram(&p->program);
        C3D_AttrInfo *attrs=C3D_GetAttrInfo();
        AttrInfo_Init(attrs);
        AttrInfo_AddLoader(attrs,0,GPU_FLOAT,3);
        AttrInfo_AddLoader(attrs,1,GPU_FLOAT,4);
        bool textured=p==&mapped || p==&surface || p==&refine;
        if (textured) AttrInfo_AddLoader(attrs,2,GPU_FLOAT,2);
        else if (p==&cards) AttrInfo_AddLoader(attrs,2,GPU_FLOAT,4);
        else C3D_TexBind(0,NULL);
        if (p==&refine) AttrInfo_AddLoader(attrs,3,GPU_FLOAT,2);
        C3D_TexEnv *env=C3D_GetTexEnv(0);
        C3D_TexEnvInit(env);
        C3D_TexEnvSrc(env,C3D_Both,GPU_PRIMARY_COLOR,textured ? GPU_TEXTURE0:0,0);
        C3D_TexEnvFunc(env,C3D_Both,textured ? GPU_MODULATE:GPU_REPLACE);
    }
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER,p->matrix,matrix);
}

static void buffers(const RwVertex *v, const float *uv) {
    C3D_BufInfo *buf=C3D_GetBufInfo();
    BufInfo_Init(buf);
    BufInfo_Add(buf,v,sizeof(*v),2,0x10);
    if (active==&mapped || active==&surface || active==&refine) BufInfo_Add(buf,uv,2*sizeof(float),1,2);
    if (active==&cards) BufInfo_Add(buf,uv,4*sizeof(float),1,2);
}

static bool valid_range(RwRange r, u32 cap) {
    return r.draws<=RW_DRAWS && r.size<=cap && r.offset<=pack.length &&
        r.size<=pack.length-r.offset && (!r.draws)==(!r.size);
}
static bool validate_mesh(const u8 *data, RwRange range, u32 textures) {
    u32 offset=0;
    for (u32 j=0;j<range.draws;++j) {
        if (range.size-offset<sizeof(RwDraw)) return false;
        const RwDraw *d=(const RwDraw *)(data+offset);
        if (!d->vertices || d->vertices>65535 || !d->indices || d->indices>RW_SLOT_SIZE/2 ||
            d->indices%3 || d->texture>=textures || d->length>range.size-offset ||
            d->length!=((sizeof(*d)+d->vertices*sizeof(RwPoint)+2*d->indices+15)&~15u)) return false;
        const u16 *idx=(const u16 *)((const u8 *)(d+1)+d->vertices*sizeof(RwPoint));
        for (u32 i=0;i<d->indices;++i) if (idx[i]>=d->vertices) return false;
        offset+=d->length;
    }
    return offset==range.size;
}
static bool validate(const u8 *data, RwRange range) {
    return validate_mesh(data,range,pack.textures);
}
static bool read_range(u8 **data,RwRange range) {
    if (!range.size) return true;
    *data=linearAlloc(range.size);
    if (!*data || fseek(file,range.offset,SEEK_SET) || fread(*data,1,range.size,file)!=range.size ||
        !validate(*data,range)) return false;
    GSPGPU_FlushDataCache(*data,range.size);
    return true;
}

typedef struct {
    int model;
    const char *name; // ASCII id for console/logs; displayed name comes from dialogue.bin
    float ax,ay,bx,by;
    float x,y,z,yaw,wait,anim_t,speed;
    bool walking,to_b;
    float dwell_a,dwell_b;
} NpcState;
enum { NPC_COUNT = 6 };
static NpcState npc_states[NPC_COUNT]={
    // model, name, patrol A -> B, current pos, yaw, wait, anim phase, speed, walking, to_b, dwell A, dwell B
    {0,"Alvor",21580,-45070,21820,-44840,21580,-45070,-1e6f,0,0,1.0f,72,true,true,3.0f,1.6f},
    {1,"Ralof",22280,-44920,22560,-44940,22280,-44920,-1e6f,0,2.2f,2.0f,78,false,true,5.0f,2.2f},
    {0,"Sven",22780,-44520,22980,-44080,22780,-44520,-1e6f,0,0.7f,3.0f,72,true,true,2.4f,1.4f},
    {0,"Faendal",23240,-43100,23460,-42650,23240,-43100,-1e6f,0,1.8f,4.0f,78,false,true,4.5f,2.0f},
    {2,"Camilla",21720,-45120,21840,-44980,21720,-45120,-1e6f,0,1.2f,0.5f,0,false,true,6.0f,6.0f}, // at the stall
    {2,"Gerdur",22640,-44640,22820,-44420,22640,-44640,-1e6f,0,0.8f,2.5f,68,true,true,2.0f,1.2f}, // main street
};
enum { INPC_COUNT = 3, DLG_COUNT = NPC_COUNT + INPC_COUNT };
// Interior residents (dialogue indices 6..8). Room coordinates are cell-local
// (room00 = Riverwood Trader, room02 = Sleeping Giant Inn), floor z = 0.
typedef struct {
    int model;
    const char *name;
    const char *room;
    float x, y, z, yaw, anim_t;
} InpcState;
static InpcState inpc_states[INPC_COUNT]={
    {0,"Orgnar","room02.bin",-500,-140,0,2.27f,0},
    {2,"Delphine","room02.bin",-250,-140,0,3.14159f,0},
    {0,"Lucan","room00.bin",-320,-280,0,3.14159f,0},
};
typedef struct { uint16_t off, len; } UiLine;
enum { DLG_NONE=0, DLG_GREET, DLG_MENU, DLG_REPLY };
enum { DLG_MAX_TOPICS=16, DLG_MAX_LINES=128, DLG_PAGE_LINES=7, DLG_MENU_LINES=7, DLG_MENU_ITEM_LINES=3 };
static u8 *dlg_data;
static size_t dlg_size;
static const RwDlgNpc *dlg_npcs;
static const RwDlgTopic *dlg_topics;
static const RwDlgText *dlg_greets, *dlg_resps;
static const RwDlgCond *dlg_conds;
static const RwDlgFaction *dlg_factions;
static const RwDlgQuest *dlg_quests;
static const RwDlgGlobal *dlg_globals;
static const char *dlg_text;
static u32 dlg_npc_count;
static bool dlg_ok;
static DlgEval dlg_eval;
typedef struct {
    int mode, npc;
    int greet, topic_sel, topic_scroll;
    int page, page_count;
    char buf[RW_DLG_MAX_RESPONSE+1];
    UiLine lines[DLG_MAX_LINES];
    int line_count;
    int visible_count;
    int topic_map[DLG_MAX_TOPICS];
    int item_show[DLG_MAX_TOPICS];
    char item_prompt[DLG_MAX_TOPICS][256];
    UiLine item_text[DLG_MAX_TOPICS][DLG_MENU_ITEM_LINES];
    float start_px, start_py, start_pz, start_nx, start_ny, start_nz;
} DialogState;
static DialogState dlg={.npc=-1};
static int dlg_talk_count[DLG_COUNT];
static void unload_dialogues(void);
static void unload_journal(void);
static void release_slots(void);
static void free_pages(Slot *pages);
static void unload_room(void);
static void rebuild_water(void);
static bool switch_region(int idx);
static void warm_cancel(void);

// Journal, inventory, merchant stock and rent (journal.bin).
static u8 *journal_data;
static size_t journal_size;
static const RwJournalHeader *journal;
static bool journal_ok;
static JrState jr;
static bool journal_open;
static int journal_sel, journal_count, journal_line_count;
static int journal_tab; // 0 = journal, 1 = inventory
static int inv_sel, inv_scroll, inv_count, inv_items[RW_JOURNAL_MAX_ITEMS];
static char inv_note[192];
static int game_day=1, game_hour=10;
static bool sleep_open, ui_prompt_bed;
static int sleep_result, sleep_day_num;
static UiLine sleep_lines[8];
static int sleep_line_count;
static char sleep_buf[256];
static const float bed_pos[3]={-700.4f,-828.7f,0.f}; // CommonBed01L in room02
typedef struct { int quest_row; const RwJournalLog *log; } JournalEntry;
static JournalEntry journal_entries[RW_JOURNAL_MAX_QUESTS];
static char journal_buf[RW_DLG_MAX_RESPONSE+1];
static UiLine journal_lines[24];
enum { TRADE_MAX_ROWS=24, TRADE_NAME_W=280, TRADE_LIST_H=123 };
typedef struct {
    bool open, sell_mode;
    int npc, sel, scroll, count;
    int item[TRADE_MAX_ROWS], stock[TRADE_MAX_ROWS], price[TRADE_MAX_ROWS];
    uint32_t form[TRADE_MAX_ROWS];
    uint8_t show[TRADE_MAX_ROWS];
    UiLine lines[TRADE_MAX_ROWS][2];
} TradeState;
static TradeState trade;
static void trade_open_panel(void);
static void journal_open_panel(void);
static bool npc_dlg_pos(int di,float p[3],float *yaw,float *anim,bool *walking,const char **name);
#ifdef RW_CAPTURE
static int debug_want_npc=-1;
#endif
static bool read_actor_maps(FILE *f,u32 count) {
    for (u32 i=0;i<count;++i) {
        u32 desc[3];
        if (fread(desc,sizeof(desc),1,f)!=1) return false;
        u32 w=desc[0],h=desc[1];
        if (w<8 || h<8 || w>256 || h>256 || (w&(w-1)) || (h&(h-1)) || desc[2]>1) return false;
        C3D_Tex *t=npc_maps+i;
        if (!C3D_TexInit(t,w,h,desc[2]?GPU_RGB565:GPU_RGBA4)) return false;
        npc_map_count=i+1;
        if (fread(t->data,2,w*h,f)!=w*h) return false;
        C3D_TexSetFilter(t,GPU_LINEAR,GPU_LINEAR);
        C3D_TexSetWrap(t,GPU_REPEAT,GPU_REPEAT);
        C3D_TexFlush(t);
    }
    return true;
}
static bool load_npc_pack(FILE *f,bool individual) {
    long length;
    u32 count=0;
    if (individual) {
        u32 header[3];
        if (fread(header,sizeof(header),1,f)!=1 || header[0]!=RW_NPC_FACE ||
            !header[2] || header[2]>RW_NPC_MAPS) { fclose(f); return false; }
        length=header[1]; count=header[2];
    } else {
        if (fseek(f,0,SEEK_END)) { fclose(f); return false; }
        length=ftell(f);
        if (fseek(f,0,SEEK_SET)) { fclose(f); return false; }
    }
    if (length<(long)sizeof(NpcHeader) || length>16*1024*1024) {
        fclose(f); record("NPC file size invalid",false); return false;
    }
    npc_data=linearAlloc((size_t)length);
    if (!npc_data || fread(npc_data,1,(size_t)length,f)!=(size_t)length) {
        fclose(f); unload_npcs(); record("NPC read failed",false); return false;
    }
    bool maps_ok=read_actor_maps(f,count);
    fclose(f);
    if (!maps_ok) { unload_npcs(); return false; }
    npc_size=(size_t)length;
    GSPGPU_FlushDataCache(npc_data,npc_size);
    const NpcHeader *h=(const NpcHeader *)npc_data;
    const u8 *end=npc_data+npc_size;
    bool bad=h->magic!=RW_NPC_MAGIC || !h->rig_count || h->rig_count>RW_NPC_RIGS ||
             !h->model_count || (individual?h->model_count!=DLG_COUNT*2:h->model_count>4) ||
             h->model_count>RW_NPC_MAX || h->models_off%4 || h->models_off>npc_size;
    for (u32 ri=0;!bad && ri<h->rig_count;++ri) {
        const NpcRigHeader *r=&h->rig[ri];
        if (r->skel_off%4 || r->idle_off%4 || r->walk_off%4 ||
            (size_t)r->skel_off+r->skel_size>npc_size || (size_t)r->idle_off+r->idle_size>npc_size ||
            (size_t)r->walk_off+r->walk_size>npc_size) bad=true;
    }
    if (bad) { unload_npcs(); record("NPC header invalid",false); return false; }
    npc_rig_count=h->rig_count;
    for (u32 ri=0;ri<npc_rig_count;++ri) {
        const NpcRigHeader *r=&h->rig[ri];
        if (osk_anim_skeleton_bind(&npc_skels[ri],npc_data+r->skel_off,r->skel_size,0)!=OSK_OK ||
            osk_anim_clip_bind(&npc_idles[ri],npc_data+r->idle_off,r->idle_size)!=OSK_OK ||
            osk_anim_clip_bind(&npc_walks[ri],npc_data+r->walk_off,r->walk_size)!=OSK_OK ||
            !osk_anim_clip_matches(&npc_idles[ri],&npc_skels[ri],&npc_skels[ri]) ||
            !osk_anim_clip_matches(&npc_walks[ri],&npc_skels[ri],&npc_skels[ri])) {
            unload_npcs(); record("NPC animation bind failed",false); return false;
        }
    }
    npc_model_count=h->model_count;
    const u8 *p=npc_data+h->models_off;
    size_t maxv=0;
    for (u32 mi=0;mi<npc_model_count;++mi) {
        if ((size_t)(end-p)<sizeof(NpcModel)) { unload_npcs(); return false; }
        NpcView *v=&npc_views[mi];
        v->desc=(const NpcModel *)p; p+=sizeof(NpcModel);
        if (v->desc->rig>=npc_rig_count || v->desc->palette_count>256 || v->desc->batch_count>64 ||
            !v->desc->vertex_count || v->desc->vertex_count>100000 || v->desc->index_count>600000) {
            unload_npcs(); return false;
        }
        if ((size_t)(end-p)<v->desc->palette_count*sizeof(NpcPalette)) { unload_npcs(); return false; }
        v->palette=(const NpcPalette *)p; p+=v->desc->palette_count*sizeof(NpcPalette);
        if ((size_t)(end-p)<v->desc->batch_count*sizeof(NpcBatch)) { unload_npcs(); return false; }
        v->batches=(const NpcBatch *)p; p+=v->desc->batch_count*sizeof(NpcBatch);
        if ((size_t)(end-p)<v->desc->vertex_count*sizeof(NpcVert)) { unload_npcs(); return false; }
        v->verts=(const NpcVert *)p; p+=v->desc->vertex_count*sizeof(NpcVert);
        if ((size_t)(end-p)<v->desc->vertex_count*2*sizeof(float)) { unload_npcs(); return false; }
        v->uvs=(const float *)p; p+=v->desc->vertex_count*2*sizeof(float);
        if ((size_t)(end-p)<v->desc->index_count*sizeof(uint16_t)) { unload_npcs(); return false; }
        v->indices=(const uint16_t *)p; p+=v->desc->index_count*sizeof(uint16_t);
        if (individual) {
            size_t pad=(16-((size_t)(p-npc_data)%16))%16;
            if ((size_t)(end-p)<pad) { unload_npcs(); return false; }
            p+=pad;
            for (u32 j=0;j<v->desc->batch_count;++j) {
                const NpcBatch *b=v->batches+j;
                if (b->texture>=count || b->vstart>v->desc->vertex_count ||
                    b->vcount>v->desc->vertex_count-b->vstart || b->istart>v->desc->index_count ||
                    b->icount>v->desc->index_count-b->istart) { unload_npcs(); return false; }
                for (u32 k=0;k<b->icount;++k)
                    if (v->indices[b->istart+k]>=b->vcount) { unload_npcs(); return false; }
            }
        }
        if (v->desc->vertex_count>maxv) maxv=v->desc->vertex_count;
    }
    npc_scratch_count=((maxv+3*64+15)&~7u);
    npc_scratch=linearAlloc(4*npc_scratch_count*sizeof(RwVertex));
    if (!npc_scratch) { unload_npcs(); record("NPC scratch allocation failed",false); return false; }
    npc_ok=true;
    for (int si=0;si<NPC_COUNT;++si) npc_states[si].z=-1e6f;
    char msg[100];
    snprintf(msg,sizeof(msg),"Townsfolk loaded: %u models %u rigs",(unsigned)npc_model_count,(unsigned)npc_rig_count);
    record(msg,false);
    return true;
}
static bool load_npcs(void) {
    FILE *f=fopen("sdmc:/3ds/Riverwood31/actors31.bin","rb");
    if (f) {
        if (load_npc_pack(f,true)) return true;
        record("Invalid actor pack, loading legacy townsfolk",false);
    }
    char path[96];
    snprintf(path,sizeof(path),"%snpcs.bin",data_root);
    f=fopen(path,"rb");
    if (!f && mounted) f=fopen("romfs:/npcs.bin","rb");
    if (!f) { record("NPC file missing",false); return false; }
    return load_npc_pack(f,false);
}
static void unload_npcs(void) {
    for (u32 i=0;i<npc_map_count;++i) C3D_TexDelete(npc_maps+i);
    npc_map_count=0;
    if (npc_scratch) linearFree(npc_scratch);
    npc_scratch=NULL; npc_scratch_count=0;
    if (npc_data) linearFree(npc_data);
    npc_data=NULL; npc_size=0; npc_model_count=0; npc_rig_count=0; npc_ok=false;
}
static u32 dlg_current_cell(void) {
    if (!inside) return 0;
    if (!strcmp(current_room,"room00.bin")) return 0x133c9; // Riverwood Trader
    if (!strcmp(current_room,"room02.bin")) return 0x133c6; // Sleeping Giant Inn
    if (!strcmp(current_room,"room04.bin")) return 0x133c8; // Alvor's House
    if (!strcmp(current_room,"room05.bin")) return 0x133ca; // Faendal's House
    if (!strcmp(current_room,"room03.bin")) return 0x133c7; // Gerdur's House
    if (!strcmp(current_room,"room01.bin")) return 0x1cb84; // Sven's House
    return 0;
}
static bool load_dialogues(void) {
    char path[96];
    snprintf(path,sizeof(path),"%sdialogue.bin",data_root);
    FILE *f=fopen(path,"rb");
    if (!f && mounted) f=fopen("romfs:/dialogue.bin","rb");
    if (!f) { record("Dialogue file missing",false); return false; }
    if (fseek(f,0,SEEK_END)) { fclose(f); return false; }
    long length=ftell(f);
    if (length<(long)sizeof(RwDlgHeader) || length>512*1024 || fseek(f,0,SEEK_SET)) {
        fclose(f); record("Dialogue size invalid",false); return false;
    }
    dlg_data=linearAlloc((size_t)length);
    if (!dlg_data || fread(dlg_data,1,(size_t)length,f)!=(size_t)length) {
        fclose(f); unload_dialogues(); record("Dialogue read failed",false); return false;
    }
    fclose(f); dlg_size=(size_t)length;
    GSPGPU_FlushDataCache(dlg_data,dlg_size);
    const RwDlgHeader *h=(const RwDlgHeader *)dlg_data;
    bool bad=h->magic!=RW_DLG_MAGIC || h->total_size!=dlg_size || !h->npc_count || h->npc_count>DLG_MAX_NPCS ||
        h->topic_count>128 || h->greet_count>256 || h->response_count>256 || h->cond_count>512 ||
        h->faction_count>256 || h->quest_count>DLG_MAX_QUESTS || h->global_count>64 ||
        h->npc_off%4 || h->topic_off%4 || h->greet_off%4 || h->response_off%4 || h->cond_off%4 ||
        h->faction_off%4 || h->quest_off%4 || h->global_off%4 || h->text_off%4;
    bad=bad || h->npc_off<sizeof(*h) || h->topic_off<h->npc_off+h->npc_count*sizeof(RwDlgNpc) ||
        h->greet_off<h->topic_off+h->topic_count*sizeof(RwDlgTopic) ||
        h->response_off<h->greet_off+h->greet_count*sizeof(RwDlgText) ||
        h->cond_off<h->response_off+h->response_count*sizeof(RwDlgText) ||
        h->faction_off<h->cond_off+h->cond_count*sizeof(RwDlgCond) ||
        h->quest_off<h->faction_off+h->faction_count*sizeof(RwDlgFaction) ||
        h->global_off<h->quest_off+h->quest_count*sizeof(RwDlgQuest) ||
        h->text_off<h->global_off+h->global_count*sizeof(RwDlgGlobal) ||
        (size_t)h->text_off+h->text_size>dlg_size || h->text_size>65536;
    if (bad) { unload_dialogues(); record("Dialogue header invalid",false); return false; }
    const RwDlgNpc *np=(const RwDlgNpc *)(dlg_data+h->npc_off);
    const RwDlgTopic *tp=(const RwDlgTopic *)(dlg_data+h->topic_off);
    const RwDlgText *gr=(const RwDlgText *)(dlg_data+h->greet_off);
    const RwDlgText *rs=(const RwDlgText *)(dlg_data+h->response_off);
    const RwDlgCond *co=(const RwDlgCond *)(dlg_data+h->cond_off);
    const RwDlgFaction *fa=(const RwDlgFaction *)(dlg_data+h->faction_off);
    const RwDlgQuest *qu=(const RwDlgQuest *)(dlg_data+h->quest_off);
    const RwDlgGlobal *gl=(const RwDlgGlobal *)(dlg_data+h->global_off);
    for (u32 i=0;!bad && i<h->npc_count;++i) {
        if ((u32)np[i].first_greet+np[i].greet_count>h->greet_count ||
            (u32)np[i].first_topic+np[i].topic_count>h->topic_count ||
            (u32)np[i].faction_first+np[i].faction_count>h->faction_count ||
            !np[i].name_len || np[i].topic_count>DLG_MAX_TOPICS || !np[i].topic_count || !np[i].greet_count ||
            (u32)np[i].name_off+np[i].name_len>h->text_size) bad=true;
    }
    for (u32 i=0;!bad && i<h->topic_count;++i) {
        if (!tp[i].prompt_len || !tp[i].count || tp[i].first+tp[i].count>h->response_count ||
            tp[i].cond_first+tp[i].cond_count>h->cond_count ||
            (u32)tp[i].prompt_off+tp[i].prompt_len>h->text_size) bad=true;
        for (u32 k=0;!bad && k<tp[i].count;++k) {
            const RwDlgText *r=&rs[tp[i].first+k];
            if (!r->text_len || r->text_len>=RW_DLG_MAX_RESPONSE ||
                (u32)r->text_off+r->text_len>h->text_size) bad=true;
        }
    }
    for (u32 i=0;!bad && i<h->greet_count;++i)
        if (!gr[i].text_len || gr[i].text_len>=RW_DLG_MAX_RESPONSE ||
            (u32)gr[i].text_off+gr[i].text_len>h->text_size) bad=true;
    for (u32 i=0;!bad && i<h->quest_count;++i)
        if (qu[i].edid_len && (u32)qu[i].edid_off+qu[i].edid_len>h->text_size) bad=true;
    if (bad) { unload_dialogues(); record("Dialogue tables invalid",false); return false; }
    dlg_npcs=np; dlg_topics=tp; dlg_greets=gr; dlg_resps=rs; dlg_conds=co;
    dlg_factions=fa; dlg_quests=qu; dlg_globals=gl;
    dlg_text=(const char *)(dlg_data+h->text_off); dlg_npc_count=h->npc_count; dlg_ok=true;
    dlg_eval_init(&dlg_eval,h);
    dlg_eval.player_race=0x13746; // Nord
    dlg_eval.player_sex=0;        // male
    dlg_eval.gold=300;            // starting purse
    dlg_eval.player_cell=0;
    memset(dlg_eval.talked,0,sizeof(dlg_eval.talked));
    // Post-Helgen start state: Unbound completed, Before the Storm stage 10
    // (Ralof's advice: go to Riverwood), Ralof's branch quest has passed 10/22/50.
    u32 mq101=dlg_eval_quest_form_by_edid(&dlg_eval,"MQ101");
    u32 mq102=dlg_eval_quest_form_by_edid(&dlg_eval,"MQ102");
    u32 mq102b=dlg_eval_quest_form_by_edid(&dlg_eval,"MQ102B");
    if (mq101) dlg_eval_set_stage(&dlg_eval,mq101,250,1);
    if (mq102) dlg_eval_set_stage(&dlg_eval,mq102,10,1);
    if (mq102b) { dlg_eval_set_stage(&dlg_eval,mq102b,10,1); dlg_eval_set_stage(&dlg_eval,mq102b,22,1); dlg_eval_set_stage(&dlg_eval,mq102b,50,1); }
    char msg[180];
    snprintf(msg,sizeof(msg),"Dialogues loaded: %u NPCs %u topics %u greetings %u conds %u quests %u globals (%s)",
             (unsigned)h->npc_count,(unsigned)h->topic_count,(unsigned)h->greet_count,(unsigned)h->cond_count,
             (unsigned)h->quest_count,(unsigned)h->global_count,
             (mq101&&mq102&&mq102b)?"MQ101=250 MQ102=10 MQ102B=10,22,50":"quest seed partial");
    record(msg,false);
    return true;
}
static void unload_dialogues(void) {
    if (dlg_data) linearFree(dlg_data);
    dlg_data=NULL; dlg_size=0; dlg_npcs=NULL; dlg_topics=NULL;
    dlg_greets=NULL; dlg_resps=NULL; dlg_conds=NULL; dlg_factions=NULL;
    dlg_quests=NULL; dlg_globals=NULL; dlg_text=NULL; dlg_npc_count=0; dlg_ok=false;
    memset(&dlg,0,sizeof(dlg)); dlg.npc=-1;
    memset(&dlg_eval,0,sizeof(dlg_eval));
}
static bool load_journal(void) {
    char path[96];
    snprintf(path,sizeof(path),"%sjournal.bin",data_root);
    FILE *f=fopen(path,"rb");
    if (!f && mounted) f=fopen("romfs:/journal.bin","rb");
    if (!f) { record("Journal file missing",false); return false; }
    if (fseek(f,0,SEEK_END)) { fclose(f); return false; }
    long length=ftell(f);
    if (length<(long)sizeof(RwJournalHeader) || length>2*1024*1024 || fseek(f,0,SEEK_SET)) {
        fclose(f); record("Journal size invalid",false); return false;
    }
    journal_data=linearAlloc((size_t)length);
    if (!journal_data || fread(journal_data,1,(size_t)length,f)!=(size_t)length) {
        fclose(f); unload_journal(); record("Journal read failed",false); return false;
    }
    fclose(f); journal_size=(size_t)length;
    GSPGPU_FlushDataCache(journal_data,journal_size);
    const RwJournalHeader *h=(const RwJournalHeader *)journal_data;
    bool bad=h->magic!=RW_JOURNAL_MAGIC || h->total_size!=journal_size ||
        !h->quest_count || h->quest_count>RW_JOURNAL_MAX_QUESTS || h->log_count>RW_JOURNAL_MAX_LOGS ||
        h->item_count>RW_JOURNAL_MAX_ITEMS || h->stock_count>RW_JOURNAL_MAX_STOCK || h->misc_count>16 ||
        h->quest_off%4 || h->log_off%4 || h->item_off%4 || h->stock_off%4 || h->misc_off%4 || h->text_off%4;
    bad=bad || h->quest_off<sizeof(*h) || h->log_off<h->quest_off+h->quest_count*sizeof(RwJournalQuest) ||
        h->item_off<h->log_off+h->log_count*sizeof(RwJournalLog) ||
        h->stock_off<h->item_off+h->item_count*sizeof(RwItemDef) ||
        h->misc_off<h->stock_off+h->stock_count*sizeof(RwStock) ||
        h->text_off<h->misc_off+h->misc_count*sizeof(RwMiscText) ||
        (size_t)h->text_off+h->text_size>journal_size || h->text_size>2*1024*1024;
    if (bad) { unload_journal(); record("Journal header invalid",false); return false; }
    const RwJournalQuest *jq=(const RwJournalQuest *)(journal_data+h->quest_off);
    const RwJournalLog *lg=(const RwJournalLog *)(journal_data+h->log_off);
    const RwItemDef *it=(const RwItemDef *)(journal_data+h->item_off);
    const RwMiscText *ms=(const RwMiscText *)(journal_data+h->misc_off);
    for (u32 i=0;!bad && i<h->quest_count;++i) {
        if (!jq[i].name_len || (u32)jq[i].name_off+jq[i].name_len>h->text_size ||
            (u32)jq[i].log_first+jq[i].log_count>h->log_count) bad=true;
    }
    for (u32 i=0;!bad && i<h->log_count;++i)
        if (!lg[i].text_len || (u32)lg[i].text_off+lg[i].text_len>h->text_size) bad=true;
    for (u32 i=0;!bad && i<h->item_count;++i)
        if (!it[i].name_len || (u32)it[i].name_off+it[i].name_len>h->text_size) bad=true;
    for (u32 i=0;!bad && i<h->misc_count;++i)
        if (!ms[i].text_len || (u32)ms[i].text_off+ms[i].text_len>h->text_size) bad=true;
    if (bad) { unload_journal(); record("Journal tables invalid",false); return false; }
    journal=h; journal_ok=true;
    jr_init_state(journal,&jr);
    journal_open=false; journal_sel=0; journal_count=0; journal_tab=0;
    inv_sel=inv_scroll=inv_count=0; inv_note[0]=0;
    game_day=1; game_hour=10; sleep_open=false; sleep_result=0; sleep_line_count=0;
    memset(&trade,0,sizeof(trade));
    char msg[128];
    snprintf(msg,sizeof(msg),"Journal loaded: %u quests %u logs %u items %u stock %u misc, gold %d",
             (unsigned)h->quest_count,(unsigned)h->log_count,(unsigned)h->item_count,
             (unsigned)h->stock_count,(unsigned)h->misc_count,dlg_eval.gold);
    record(msg,false);
    return true;
}
static void unload_journal(void) {
    if (journal_data) linearFree(journal_data);
    journal_data=NULL; journal_size=0; journal=NULL; journal_ok=false;
    journal_open=false; journal_sel=0; journal_count=0; journal_line_count=0;
    memset(&jr,0,sizeof(jr));
    memset(&trade,0,sizeof(trade));
    journal_tab=0; inv_sel=inv_scroll=inv_count=0; inv_note[0]=0;
    sleep_open=false; sleep_line_count=0; game_day=1; game_hour=10;
}

// Returns the region to cross into when the player is within MARGIN of an
// edge of the current region and moving outward (velocity along that axis),
// or the region containing an already outside point. -1 = stay / no region.
static int region_at(float x,float y);
static int region_cross_target(float px,float py,const float *vel) {
    if (cur_region<0) return -1;
    const RwRegionEntry *e=&reg_entries[cur_region];
    float x0=e->cell_x*RW_CELL_SIZE, y0=e->cell_y*RW_CELL_SIZE;
    float x1=x0+RW_CELLS_X*RW_CELL_SIZE, y1=y0+RW_CELLS_Y*RW_CELL_SIZE;
    const float M=140.f;
    bool in=px>=x0 && px<x1 && py>=y0 && py<y1;
    if (!in) return region_at(px,py);
    float vx=vel?vel[0]:0.f, vy=vel?vel[1]:0.f;
    int w;
    if (px<x0+M && vx<-20.f && (w=region_at(x0-16.f,py))>=0 && w!=cur_region) return w;
    if (px>x1-M && vx> 20.f && (w=region_at(x1+16.f,py))>=0 && w!=cur_region) return w;
    if (py<y0+M && vy<-20.f && (w=region_at(px,y0-16.f))>=0 && w!=cur_region) return w;
    if (py>y1-M && vy> 20.f && (w=region_at(px,y1+16.f))>=0 && w!=cur_region) return w;
    return -1;
}
// Region the player will most likely enter next: nearest edge within MARGIN
// when moving outward (or when already close to it). -1 = none.
static int region_prefetch_target(float px,float py,const float *vel) {
    if (cur_region<0) return -1;
    const RwRegionEntry *e=&reg_entries[cur_region];
    float x0=e->cell_x*RW_CELL_SIZE, y0=e->cell_y*RW_CELL_SIZE;
    float x1=x0+RW_CELLS_X*RW_CELL_SIZE, y1=y0+RW_CELLS_Y*RW_CELL_SIZE;
    if (px<x0||px>=x1||py<y0||py>=y1) return -1;
    const float M=4500.f, NEAR=600.f;
    float vx=vel?vel[0]:0.f, vy=vel?vel[1]:0.f;
    float best=1e9f; int w=-1, t;
    if (px-x0<M && (vx<-20.f || (px-x0<NEAR && vx<=20.f)) && px-x0<best)
        if ((t=region_at(x0-16.f,py))>=0 && t!=cur_region) { best=px-x0; w=t; }
    if (x1-px<M && (vx>20.f || (x1-px<NEAR && vx>=-20.f)) && x1-px<best)
        if ((t=region_at(x1+16.f,py))>=0 && t!=cur_region) { best=x1-px; w=t; }
    if (py-y0<M && (vy<-20.f || (py-y0<NEAR && vy<=20.f)) && py-y0<best)
        if ((t=region_at(px,y0-16.f))>=0 && t!=cur_region) { best=py-y0; w=t; }
    if (y1-py<M && (vy>20.f || (y1-py<NEAR && vy>=-20.f)) && y1-py<best)
        if ((t=region_at(px,y1+16.f))>=0 && t!=cur_region) { best=y1-py; w=t; }
    return best<1e9f ? w : -1;
}
static void region_clamp_point(int idx,float *px,float *py) {
    const RwRegionEntry *e=&reg_entries[idx];
    float x0=e->cell_x*RW_CELL_SIZE+24.f, x1=(e->cell_x+RW_CELLS_X)*RW_CELL_SIZE-24.f;
    float y0=e->cell_y*RW_CELL_SIZE+24.f, y1=(e->cell_y+RW_CELLS_Y)*RW_CELL_SIZE-24.f;
    *px=fminf(x1,fmaxf(x0,*px));
    *py=fminf(y1,fmaxf(y0,*py));
}
static FILE *open_data_file(const char *rel,const char *mode) {
    char path[160];
    snprintf(path,sizeof(path),"%s%s",data_root,rel);
    FILE *f=fopen(path,mode);
    if (!f && solitude && !strchr(rel,'/') && strcmp(rel,"regions.bin")) {
        snprintf(path,sizeof(path),"sdmc:/3ds/Riverwood29/%s",rel);
        f=fopen(path,mode);
    }
    if (!f && mounted) {
        snprintf(path,sizeof(path),"romfs:/%s",rel);
        f=fopen(path,mode);
    }
    return f;
}
static bool load_registry(void) {
    if (solitude) data_root="sdmc:/3ds/Solitude37/";
    const char *roots[]={"sdmc:/3ds/Riverwood29/","sdmc:/3ds/Riverwood27/","sdmc:/3ds/Riverwood26/","sdmc:/3ds/Riverwood25/","sdmc:/3ds/Riverwood24/","sdmc:/3ds/Riverwood23/"};
    for (unsigned i=0;!solitude && i<sizeof(roots)/sizeof(roots[0]);++i) {
        char path[96];
        snprintf(path,sizeof(path),"%sregions.bin",roots[i]);
        FILE *probe=fopen(path,"rb");
        if (probe) { fclose(probe); data_root=roots[i]; break; }
    }
    FILE *f=open_data_file("regions.bin","rb");
    if (!f) return false;
    fseek(f,0,SEEK_END);
    long len=ftell(f);
    fseek(f,0,SEEK_SET);
    if (len<(long)sizeof(RwRegionsHeader) || len>64*1024*1024) { fclose(f); return false; }
    reg_buf=malloc((size_t)len);
    bool ok=reg_buf && fread(reg_buf,(size_t)len,1,f)==1;
    fclose(f);
    if (!ok) { free(reg_buf); reg_buf=NULL; return false; }
    memcpy(&reg_header,reg_buf,sizeof(reg_header));
    ok=reg_header.magic==RW_REGION_MAGIC && reg_header.count && reg_header.count<=RW_MAX_REGIONS &&
        reg_header.cols && reg_header.rows && reg_header.cell_w && reg_header.cell_h &&
        reg_header.entries_off==sizeof(RwRegionsHeader) &&
        (u64)reg_header.entries_off+(u64)reg_header.count*sizeof(RwRegionEntry)==reg_header.doors_off &&
        (u64)reg_header.doors_off+(u64)reg_header.door_total*sizeof(RwDoor)<=(u64)len;
    if (!ok) { free(reg_buf); reg_buf=NULL; return false; }
    reg_entries=(RwRegionEntry *)(reg_buf+reg_header.entries_off);
    reg_doors=(RwDoor *)(reg_buf+reg_header.doors_off);
    size_t grid_n=(size_t)reg_header.cols*reg_header.rows;
    reg_grid=malloc(grid_n*sizeof(int));
    if (!reg_grid) return false;
    for (size_t i=0;i<grid_n;++i) reg_grid[i]=-1;
    river_region=-1;
    for (u32 i=0;i<reg_header.count;++i) {
        const RwRegionEntry *e=&reg_entries[i];
        int gx=(e->cell_x-reg_header.origin_x0)/(int)reg_header.cell_w;
        int gy=(e->cell_y-reg_header.origin_y0)/(int)reg_header.cell_h;
        if (gx>=0 && gy>=0 && gx<(int)reg_header.cols && gy<(int)reg_header.rows)
            reg_grid[gy*(int)reg_header.cols+gx]=(int)i;
        if (e->cell_x==4 && e->cell_y==-13) river_region=(int)i;
    }
    if (river_region<0) river_region=0;
    return true;
}
static int region_at(float x,float y) {
    if (!reg_grid || !reg_header.count) return -1;
    int cx=(int)floorf(x/RW_CELL_SIZE), cy=(int)floorf(y/RW_CELL_SIZE);
    int rx=cx-reg_header.origin_x0, ry=cy-reg_header.origin_y0;
    int spanx=(int)(reg_header.cols*reg_header.cell_w), spany=(int)(reg_header.rows*reg_header.cell_h);
    if (rx<0 || ry<0 || rx>=spanx || ry>=spany) return -1;
    return reg_grid[(ry/(int)reg_header.cell_h)*(int)reg_header.cols+rx/(int)reg_header.cell_w];
}
static void unload_region(void) {
    warm_cancel();
    free(floor_map); floor_map=NULL;
    if (inside) { unload_room(); inside=false; active_door=-1; }
    release_slots();
    if (file) { fclose(file); file=NULL; }
    for (int i=0;i<RW_TEXTURES;++i) if (tex[i].data) C3D_TexDelete(tex+i);
    memset(tex,0,sizeof(tex));
    for (int i=0;i<RW_PAGES;++i) {
        if (land[i]) { linearFree(land[i]); land[i]=NULL; }
        if (low[i]) { linearFree(low[i]); low[i]=NULL; }
    }
    physics_cleanup();
    have_water=false;
    reading=-1; resident=0;
    for (int p=0;p<RW_PAGES;++p) failed_page[p]=false;
    cur_region=-1;
}
// CRW1 adds a stored length after width/height. Zero means raw RGBA4.
// Only one loader runs at a time; decode directly into the final GPU buffer.
static char texture_block[512*512*2];
static bool texture_format(const RwHeader *h,u32 *width,GPU_TEXCOLOR *format) {
    u32 tag=*width>>16;
    if (tag && (h->reserved[0]!=RW_VISUAL_TAG || tag!=RW_FMT_RGB565)) return false;
    *format=tag==RW_FMT_RGB565 ? GPU_RGB565 : GPU_RGBA4;
    *width&=0xffff;
    return true;
}
static bool decode_texture(C3D_Tex *texture,u32 stored) {
    int bytes=texture->width*texture->height*2;
    return !stored || LZ4_decompress_safe(texture_block,texture->data,stored,bytes)==bytes;
}
static bool load_region(int idx) {
    if (idx<0 || (u32)idx>=reg_header.count) return false;
    const RwRegionEntry *e=&reg_entries[idx];
    char rel[64];
    snprintf(rel,sizeof(rel),"regions/%s",e->file);
    FILE *nf=open_data_file(rel,"rb");
    if (!nf) { record("Region open failed",false); return false; }
    setvbuf(nf,NULL,_IOFBF,65536);
    bool had=cur_region>=0;
    OskPlayer saved=player;
    if (had) unload_region();
    file=nf;
    bool ok=fread(&pack,sizeof(pack),1,file)==1 && (pack.magic==RW_MAGIC || pack.magic==RW_LZ4_MAGIC) &&
        pack.textures && pack.textures<=RW_TEXTURES &&
        pack.doors<=RW_DOORS &&
        pack.origin_cx==e->cell_x && pack.origin_cy==e->cell_y &&
        (floor_map=malloc(sizeof(RwFloor))) &&
        fread(floor_map,sizeof(RwFloor),1,file)==1;
    if (!ok) record("Region header invalid",false);
    have_water=false;
    if (ok) {
        rw_origin_x=pack.origin_cx*RW_CELL_SIZE; rw_origin_y=pack.origin_cy*RW_CELL_SIZE;
        status("Loading collision");
        ok=physics_load_exterior(file,&pack);
    }
    if (ok) {
        status("Loading diffuse maps");
        for (u32 i=0;i<pack.textures;++i) {
            u32 w,h,stored=0;
            GPU_TEXCOLOR format;
            if (!fread(&w,4,1,file) || !fread(&h,4,1,file) || !texture_format(&pack,&w,&format) ||
                w<8 || h<8 || w>512 || h>512 ||
                (pack.magic==RW_LZ4_MAGIC && !fread(&stored,4,1,file)) || stored>=w*h*2 ||
                (w&(w-1)) || (h&(h-1)) || !C3D_TexInit(tex+i,w,h,format) ||
                !fread(stored ? texture_block : tex[i].data,stored ? stored : w*h*2,1,file) ||
                !decode_texture(tex+i,stored)) { ok=false; break; }
            C3D_TexSetFilter(tex+i,GPU_LINEAR,GPU_LINEAR);
            C3D_TexSetWrap(tex+i,i<=RW_PAGES ? GPU_CLAMP_TO_EDGE:GPU_REPEAT,
                                 i<=RW_PAGES ? GPU_CLAMP_TO_EDGE:GPU_REPEAT);
            C3D_TexFlush(tex+i);
        }
    }
    if (ok) {
        status("Loading LAND and distant meshes");
        for (int p=0;p<RW_PAGES;++p) {
            RwPage *pg=pack.pages+p;
            if (!valid_range(pg->land,RW_SLOT_SIZE) || !valid_range(pg->distant,RW_SLOT_SIZE) ||
                !valid_range(pg->detail,RW_SLOT_SIZE) ||
                pg->land.draws!=1 || !read_range(land+p,pg->land) || !read_range(low+p,pg->distant)) { ok=false; break; }
            if (pg->wet) {
                if (!isfinite(pg->water) || fabsf(pg->water)>30000) { ok=false; break; }
                have_water=true;
            }
        }
    }
    if (ok) ok=physics_land(&pack,land);
    if (ok) release_slots();
    if (!ok) {
        unload_region();
        if (had) player=saved;
        record("Region load failed",false);
        return false;
    }
    cur_region=idx;
    if (had) player=saved;
    reading=-1; resident=0;
    for (int p=0;p<RW_PAGES;++p) failed_page[p]=false;
    if (env_built) rebuild_water();
    char msg[160];
    snprintf(msg,sizeof(msg),"Region %d loaded: %s cells (%d,%d) %u textures %u doors %lu KiB linear free",
             idx,e->file,(int)e->cell_x,(int)e->cell_y,(unsigned)pack.textures,(unsigned)pack.doors,
             (unsigned long)(linearSpaceFree()/1024));
    record(msg,false);
    return true;
}
// ---- cooperative prefetch of the neighbouring region ----------------------
// While the player walks toward a region edge, the target region is loaded
// incrementally after each rendered frame: chunked SD reads, texture
// creation, LAND/low pages and a second exterior collision world. Crossing
// the border swaps these buffers in (activate_warm) instead of waiting for a
// synchronous region load (~2.8 s in Azahar).
enum { WARM_CHUNK=32*1024 };
enum { WI_NONE, WI_HDR, WI_FLOOR, WI_TEXWH, WI_TEXDATA, WI_LAND, WI_LOW, WI_BLOB, WI_INST };
enum { WP_HDR, WP_FLOOR, WP_TEXWH, WP_TEXDATA, WP_PAGES, WP_BLOB, WP_INST, WP_FINISH };
static RwHeader warm_pack;
static C3D_Tex warm_tex[RW_TEXTURES];
static u8 *warm_land[RW_PAGES], *warm_low[RW_PAGES];
static OskCollisionWorld *warm_world_o;
static void *warm_world_mem;
static u8 *warm_shapes;
static bool warm_have_water;
static Slot warm_slots[RW_SLOTS];
static struct {
    bool active, ready, wet, returning;
    int target, phase, item;
    FILE *file;
    u64 t0, bytes;
    u32 offset;
    int frames, idle_frames;
    u32 tex_i, tex_created, page_i, sub, wh[3];
    u8 *dst, *pending, *col_blob;
    RwInstance *col_inst;
    size_t need, have;
} warm;

static void warm_release(void) {
    free_pages(warm_slots);
    warm.returning=false;
    free(warm_floor); warm_floor=NULL;
    for (u32 i=0;i<warm.tex_created && i<RW_TEXTURES;++i)
        if (warm_tex[i].data) C3D_TexDelete(&warm_tex[i]);
    memset(warm_tex,0,sizeof(warm_tex));
    for (int i=0;i<RW_PAGES;++i) {
        if (warm_land[i]) { linearFree(warm_land[i]); warm_land[i]=NULL; }
        if (warm_low[i]) { linearFree(warm_low[i]); warm_low[i]=NULL; }
    }
    if (warm.pending) { linearFree(warm.pending); warm.pending=NULL; }
    free(warm.col_blob); warm.col_blob=NULL;
    free(warm.col_inst); warm.col_inst=NULL;
    free(warm_world_mem); warm_world_mem=NULL; warm_world_o=NULL;
    free(warm_shapes); warm_shapes=NULL;
    warm.tex_i=warm.tex_created=warm.page_i=warm.sub=0;
    warm.phase=WP_HDR; warm.item=WI_NONE;
    warm.dst=NULL; warm.need=warm.have=0;
    warm.wet=false;
}
static void warm_cancel(void) {
    if (warm.active || warm.ready) {
        char msg[96];
        snprintf(msg,sizeof(msg),warm.returning?"Return cache released: %d":"Region prefetch cancelled: %d (%llu bytes)",warm.target,
                 (unsigned long long)warm.bytes);
        record(msg,false);
    }
    if (warm.file) { fclose(warm.file); warm.file=NULL; }
    warm_release();
    warm.active=warm.ready=false; warm.target=-1;
}
static bool warm_range_ok(RwRange r,u32 cap) {
    return r.draws<=RW_DRAWS && r.size<=cap && r.offset<=warm_pack.length &&
           r.size<=warm_pack.length-r.offset && (!r.draws)==(!r.size);
}
static bool warm_begin(int idx) {
    if (idx<0 || (u32)idx>=reg_header.count || idx==cur_region || warm.active || warm.ready) return false;
    if (warm.file) { fclose(warm.file); warm.file=NULL; }
    warm_release();
    warm.target=-1; warm.bytes=0; warm.frames=warm.idle_frames=0;
    const RwRegionEntry *e=&reg_entries[idx];
    char rel[64];
    snprintf(rel,sizeof(rel),"regions/%s",e->file);
    FILE *f=open_data_file(rel,"rb");
    if (!f) return false;
    warm_floor=malloc(sizeof(RwFloor));
    if (!warm_floor) { fclose(f); return false; }
    setvbuf(f,NULL,_IOFBF,WARM_CHUNK);
    warm.offset=0;
    warm.file=f; warm.target=idx; warm.active=true; warm.ready=false;
    warm.phase=WP_HDR; warm.item=WI_NONE; warm.have=warm.need=0;
    warm.tex_i=warm.tex_created=warm.page_i=warm.sub=0;
    warm.t0=osGetTime();
    char msg[96];
    snprintf(msg,sizeof(msg),"Region prefetch start: %d -> %d (%s)",cur_region,idx,e->file);
    record(msg,false);
    return true;
}
static bool warm_finish(void) {
    OskCollisionWorld *w=NULL; void *mem=NULL;
    if (!physics_ext_alloc(&warm_pack,&w,&mem)) return false;
    warm_world_o=w; warm_world_mem=mem;
    warm_shapes=warm.col_blob; warm.col_blob=NULL;
    if (!physics_ext_build(w,&warm_pack,warm_shapes,warm.col_inst)) return false;
    free(warm.col_inst); warm.col_inst=NULL;
    if (!physics_land_for(&warm_pack,warm_land,w,
                          warm_pack.origin_cx*RW_CELL_SIZE,warm_pack.origin_cy*RW_CELL_SIZE)) return false;
    warm_have_water=warm.wet;
    return true;
}
static int warm_next(void) {
    for (;;) {
        switch (warm.phase) {
        case WP_HDR:
            warm.item=WI_HDR; warm.dst=(u8*)&warm_pack; warm.need=sizeof(warm_pack); warm.have=0;
            return 1;
        case WP_FLOOR:
            warm.item=WI_FLOOR; warm.dst=(u8*)warm_floor; warm.need=sizeof(RwFloor); warm.have=0;
            return 1;
        case WP_TEXWH:
            warm.wh[2]=0;
            warm.item=WI_TEXWH; warm.dst=(u8*)warm.wh;
            warm.need=warm_pack.magic==RW_LZ4_MAGIC ? 12 : 8; warm.have=0;
            return 1;
        case WP_TEXDATA: {
            u32 w=warm.wh[0], h=warm.wh[1];
            warm.item=WI_TEXDATA;
            warm.dst=warm.wh[2] ? (u8*)texture_block : (u8*)warm_tex[warm.tex_i].data;
            warm.need=warm.wh[2] ? warm.wh[2] : (size_t)w*h*2; warm.have=0;
            return 1;
        }
        case WP_PAGES: {
            if (warm.page_i>=(u32)RW_PAGES) { warm.phase=WP_FINISH; break; }
            const RwPage *pg=&warm_pack.pages[warm.page_i];
            if (!warm_range_ok(pg->land,RW_SLOT_SIZE) || !warm_range_ok(pg->distant,RW_SLOT_SIZE) ||
                !warm_range_ok(pg->detail,RW_SLOT_SIZE) || pg->land.draws!=1) return -1;
            if (pg->wet) {
                if (!isfinite(pg->water) || fabsf(pg->water)>30000) return -1;
                warm.wet=true;
            }
            RwRange r=warm.sub ? pg->distant : pg->land;
            if (!r.size) {
                if (warm.sub) { warm_low[warm.page_i]=NULL; warm.sub=0; ++warm.page_i; }
                else { warm_land[warm.page_i]=NULL; warm.sub=1; }
                break;
            }
            if (warm.offset!=r.offset && fseek(warm.file,r.offset,SEEK_SET)) return -1;
            warm.offset=r.offset;
            warm.pending=linearAlloc(r.size);
            if (!warm.pending) return -1;
            warm.item=warm.sub?WI_LOW:WI_LAND;
            warm.dst=warm.pending; warm.need=r.size; warm.have=0;
            return 1;
        }
        case WP_BLOB:
            if (!warm_pack.bytes) { warm.phase=WP_INST; break; }
            warm.col_blob=malloc(warm_pack.bytes);
            if (!warm.col_blob) return -1;
            warm.item=WI_BLOB; warm.dst=warm.col_blob; warm.need=warm_pack.bytes; warm.have=0;
            return 1;
        case WP_INST:
            if (!warm_pack.instances) { warm.phase=WP_TEXWH; break; }
            warm.col_inst=malloc((size_t)warm_pack.instances*sizeof(RwInstance));
            if (!warm.col_inst) return -1;
            warm.item=WI_INST; warm.dst=(u8*)warm.col_inst;
            warm.need=(size_t)warm_pack.instances*sizeof(RwInstance); warm.have=0;
            return 1;
        case WP_FINISH:
            if (!warm_finish()) return -1;
            warm.active=false; warm.ready=true;
            {
                char msg[160];
                snprintf(msg,sizeof(msg),"Region prefetch ready: %d (%s, %llu ms, %d frames, %llu bytes, %lu KiB free)",
                         warm.target,reg_entries[warm.target].file,
                         (unsigned long long)(osGetTime()-warm.t0),warm.frames,
                         (unsigned long long)warm.bytes,(unsigned long)(linearSpaceFree()/1024));
                record(msg,false);
            }
            return 0;
        default: return -1;
        }
    }
}
static int warm_done_item(void) {
    switch (warm.item) {
    case WI_HDR:
        if ((warm_pack.magic!=RW_MAGIC && warm_pack.magic!=RW_LZ4_MAGIC) ||
            !warm_pack.textures || warm_pack.textures>RW_TEXTURES ||
            warm_pack.doors>RW_DOORS || warm_pack.bytes>32*1024*1024 ||
            warm_pack.instances>8192 ||
            (warm_pack.instances && warm_pack.bytes<sizeof(OskColShape)) ||
            warm_pack.origin_cx!=reg_entries[warm.target].cell_x ||
            warm_pack.origin_cy!=reg_entries[warm.target].cell_y) return -1;
        warm.wet=false; warm.tex_i=0; warm.page_i=0; warm.sub=0;
        warm.phase=WP_FLOOR;
        return 0;
    case WI_FLOOR:
        warm.phase=WP_BLOB;
        return 0;
    case WI_TEXWH: {
        GPU_TEXCOLOR format;
        if (!texture_format(&warm_pack,&warm.wh[0],&format)) return -1;
        u32 w=warm.wh[0], h=warm.wh[1];
        if (w<8 || h<8 || w>512 || h>512 || (w&(w-1)) || (h&(h-1)) || warm.wh[2]>=w*h*2) return -1;
        if (!C3D_TexInit(&warm_tex[warm.tex_i],w,h,format) || !warm_tex[warm.tex_i].data) return -1;
        C3D_TexSetFilter(&warm_tex[warm.tex_i],GPU_LINEAR,GPU_LINEAR);
        C3D_TexSetWrap(&warm_tex[warm.tex_i],
                       warm.tex_i<=RW_PAGES ? GPU_CLAMP_TO_EDGE:GPU_REPEAT,
                       warm.tex_i<=RW_PAGES ? GPU_CLAMP_TO_EDGE:GPU_REPEAT);
        warm.tex_created=warm.tex_i+1;
        warm.phase=WP_TEXDATA;
        return 0;
    }
    case WI_TEXDATA:
        if (!decode_texture(&warm_tex[warm.tex_i],warm.wh[2])) return -1;
        C3D_TexFlush(&warm_tex[warm.tex_i]);
        ++warm.tex_i;
        warm.phase=(warm.tex_i<warm_pack.textures)?WP_TEXWH:WP_PAGES;
        return 0;
    case WI_LAND:
    case WI_LOW: {
        const RwPage *pg=&warm_pack.pages[warm.page_i];
        RwRange r=warm.sub ? pg->distant : pg->land;
        if (!validate_mesh(warm.pending,r,warm_pack.textures)) return -1;
        GSPGPU_FlushDataCache(warm.pending,r.size);
        if (warm.sub) {
            warm_low[warm.page_i++]=warm.pending;
            warm.sub=0;
        } else {
            warm_land[warm.page_i]=warm.pending;
            warm.sub=1;
        }
        warm.pending=NULL;
        return 0;
    }
    case WI_BLOB:
        warm.phase=WP_INST;
        return 0;
    case WI_INST:
        warm.phase=WP_TEXWH;
        return 0;
    default: return -1;
    }
}
// One unit of work: either one bounded read or one short preparation step.
// Returns true when more work remains.
static bool warm_step(void) {
    if (!warm.active) return false;
    if (warm.need && warm.have<warm.need) {
        size_t left=warm.need-warm.have;
        size_t chunk=left>(size_t)WARM_CHUNK?(size_t)WARM_CHUNK:left;
        size_t got=fread(warm.dst+warm.have,1,chunk,warm.file);
        warm.bytes+=got; warm.have+=got; warm.offset+=got;
        if (got!=chunk) { record("Region prefetch read failed",false); warm.target=-1; warm_cancel(); return false; }
        if (warm.have<warm.need) return true;
        warm.need=warm.have=0;
        if (warm_done_item()!=0) { record("Region prefetch item failed",false); warm.target=-1; warm_cancel(); return false; }
    }
    int r=warm_next();
    if (r<0) { record("Region prefetch build failed",false); warm.target=-1; warm_cancel(); return false; }
    return r>0;
}
// Swap ownership, not the contents of the GPU allocations. The previous
// exterior now occupies the one neighbour slot until another one is needed.
static bool activate_warm(int idx) {
    if (!warm.ready || warm.target!=idx || inside) return false;
    u64 t0=osGetTime();
    int prev=cur_region;
    bool hit=warm.returning;
    u32 count=pack.textures>warm_pack.textures?pack.textures:warm_pack.textures;
    for (u32 i=0;i<count;++i) {
        C3D_Tex t=tex[i]; tex[i]=warm_tex[i]; warm_tex[i]=t;
    }
    warm.tex_created=pack.textures;
    for (int i=0;i<RW_PAGES;++i) {
        u8 *p=land[i]; land[i]=warm_land[i]; warm_land[i]=p;
        p=low[i]; low[i]=warm_low[i]; warm_low[i]=p;
    }
    // Both decoders are idle. Reuse their scratch rather than the ARM stack.
    _Static_assert(sizeof(pack)<=sizeof(texture_block),"region header scratch");
    memcpy(texture_block,&pack,sizeof(pack));
    pack=warm_pack;
    memcpy(&warm_pack,texture_block,sizeof(pack));
    int16_t (*floor_old)[RW_W]=floor_map; floor_map=warm_floor; warm_floor=floor_old;
    FILE *old=file; file=warm.file; warm.file=old;
    physics_swap_exterior(&warm_world_o,&warm_world_mem,&warm_shapes);
    bool water=have_water; have_water=warm_have_water; warm_have_water=water;
    rw_origin_x=pack.origin_cx*RW_CELL_SIZE; rw_origin_y=pack.origin_cy*RW_CELL_SIZE;
    int restored=0;
    for (int i=0;i<RW_SLOTS;++i) {
        Slot s=slots[i]; slots[i]=warm_slots[i]; warm_slots[i]=s;
        if (slots[i].page>=0 && slots[i].loaded==pack.pages[slots[i].page].detail.size) ++restored;
    }
    reading=-1; resident=restored;
    for (int p=0;p<RW_PAGES;++p) failed_page[p]=false;
    cur_region=idx;
    warm.active=false; warm.ready=warm.returning=true;
    warm.target=prev; warm.bytes=0; warm.idle_frames=0;
    if (linearSpaceFree()<16*1024*1024) warm_cancel();
    if (env_built) rebuild_water();
    char msg[160];
    snprintf(msg,sizeof(msg),"Region switch (%s): %d -> %d (%s, cells %d,%d, %llu ms), restored pages %d",
             hit?"return cache":"prefetched",prev,idx,reg_entries[idx].file,
             (int)reg_entries[idx].cell_x,(int)reg_entries[idx].cell_y,
             (unsigned long long)(osGetTime()-t0),restored);
    record(msg,false);
    return true;
}
static bool switch_region(int idx) {
    if (idx<0 || idx==cur_region) return false;
    // A late prediction still owns useful bytes. Finish only the missing tail.
    if (warm.active && warm.target==idx) {
        u64 start=osGetTime(), reused=warm.bytes;
        while (warm.active && warm_step()) {}
        char msg[112];
        snprintf(msg,sizeof(msg),"Region prefetch tail: %d (%llu bytes retained, %llu ms, ready=%d)",
                 idx,(unsigned long long)reused,(unsigned long long)(osGetTime()-start),warm.ready);
        record(msg,false);
    }
    if (warm.ready && warm.target==idx && activate_warm(idx)) return true;
    warm_cancel();
    int prev=cur_region;
    status("Loading region");
    u64 t0=osGetTime();
    if (!load_region(idx)) {
        char msg[96];
        snprintf(msg,sizeof(msg),"Region switch %d -> %d failed",prev,idx);
        record(msg,false);
        return false;
    }
    char msg[128];
    snprintf(msg,sizeof(msg),"Region switch: %d -> %d (%s, cells %d,%d, %llu ms)",
             prev,idx,reg_entries[idx].file,(int)reg_entries[idx].cell_x,(int)reg_entries[idx].cell_y,
             (unsigned long long)(osGetTime()-t0));
    record(msg,false);
    return true;
}
static bool load_globals(void) {
    if (solitude) return true;
    status("Loading townsfolk");
    load_npcs();
    load_dialogues();
    load_journal();
    return true;
}
static void free_pages(Slot *pages) {
    for (int i=0;i<RW_SLOTS;++i) {
        clusters_clear(&pages[i].clusters);
        if (pages[i].data) linearFree(pages[i].data);
        pages[i]=(Slot){.page=-1};
    }
}
static void release_slots(void) {
    free_pages(slots);
    reading=-1;
    resident=0;
}
static FILE *open_room_file(const char *name) {
    char path[96];
    snprintf(path,sizeof(path),"%srooms/%s",data_root,name);
    FILE *f=fopen(path,"rb");
    if (!f && mounted) {
        snprintf(path,sizeof(path),"romfs:/rooms/%s",name);
        f=fopen(path,"rb");
    }
    return f;
}
static bool load_room(const char *name) {
    FILE *f=open_room_file(name);
    if (!f) { record("Room open failed",false); return false; }
    setvbuf(f,NULL,_IOFBF,32768);
    RwRoomHeader rh;
    const char *stage="header";
    bool ok=fread(&rh,sizeof(rh),1,f) && rh.magic==RW_ROOM_MAGIC &&
        rh.draws && rh.draws<=RW_DRAWS && rh.mesh_size && rh.mesh_size<=RW_ROOM_SIZE &&
        rh.bytes<=RW_ROOM_BLOB && rh.instances && rh.instances<=8192;
    if (ok) {
        stage="collision";
        ok=physics_load_room(f,&rh);
    }
    if (ok) {
        stage="mesh alloc";
        room_mesh=linearAlloc(rh.mesh_size);
        ok=room_mesh!=NULL;
    }
    if (ok) {
        stage="mesh read";
        ok=fread(room_mesh,1,rh.mesh_size,f)==rh.mesh_size;
    }
    if (ok) {
        stage="validate";
        RwRange range={0,rh.mesh_size,rh.draws};
        ok=validate(room_mesh,range);
        if (ok) {
            room_range=range;
            clusters_begin(&room_clusters,room_mesh,range);
            GSPGPU_FlushDataCache(room_mesh,rh.mesh_size);
        }
    }
    fclose(f);
    if (!ok) {
        if (room_mesh) { linearFree(room_mesh); room_mesh=NULL; }
        physics_unload_room();
        char msg[80];
        snprintf(msg,sizeof(msg),"Room failed [%s]: %s",stage,name);
        record(msg,false);
        return false;
    }
    snprintf(current_room,sizeof(current_room),"%s",name);
    return true;
}
static void unload_room(void) {
    clusters_clear(&room_clusters);
    if (room_mesh) { linearFree(room_mesh); room_mesh=NULL; }
    physics_unload_room();
    current_room[0]=0;
    room_range=(RwRange){0,0,0};
}
static bool near_point(const float *pos,const float *door) {
    float x=pos[0]-door[0],y=pos[1]-door[1];
    return x*x+y*y<180*180 && fabsf(pos[2]-door[2])<145;
}
static int near_outside_door(void) {
    int found=-1;
    for (u32 i=0;i<pack.doors;++i)
        if (near_point(player.pos,pack.door[i].outside_door)) found=i;
    return found;
}
static int near_inside_door(const char *roomfile) {
    int found=-1;
    for (u32 i=0;i<pack.doors;++i)
        if (!strcmp(pack.door[i].file,roomfile) && near_point(player.pos,pack.door[i].inside_door))
            found=i;
    return found;
}
static int find_inn_door(void) {
    for (u32 i=0;i<pack.doors;++i) if (strstr(pack.door[i].name,solitude?"WinkingSkeever":"Sleeping Giant")) return i;
    return 0;
}
#ifdef RW_CAPTURE
static int find_door_named(const char *name,int nth) {
    for (u32 ri=0;ri<reg_header.count;++ri) {
        const RwRegionEntry *e=&reg_entries[ri];
        for (u32 d=0;d<e->door_count && d<RW_DOORS;++d) {
            const RwDoor *dr=&reg_doors[e->door_off+d];
            if (strcmp(dr->name,name)) continue;
            if (nth--) continue;
            if ((int)ri!=cur_region && !switch_region((int)ri)) return -1;
            return (int)d;
        }
    }
    return -1;
}
#endif
static bool enter_door(int i) {
    if (inside || room_mesh || i<0 || (u32)i>=pack.doors) return false;
    warm_cancel();
    release_slots();
    status("Loading interior");
    if (!load_room(pack.door[i].file)) {
        return false;
    }
    inside=true; active_door=i;
    osk_player_place(&player,pack.door[i].inside_spawn,pack.door[i].inside_spawn[5]);
    char msg[80];
    snprintf(msg,sizeof(msg),"Entered %s",pack.door[i].name);
    record(msg,false);
    return true;
}
static void exit_door(int link) {
    int i=(link>=0 && (u32)link<pack.doors) ? link : active_door;
    if (i<0 || (u32)i>=pack.doors) i=0;
    const char *name=pack.door[i].name;
    unload_room();
    inside=false;
    active_door=-1;
    osk_player_place(&player,pack.door[i].outside_spawn,pack.door[i].outside_spawn[5]);
    char msg[80];
    snprintf(msg,sizeof(msg),"Outside %s",name);
    record(msg,false);
}
static void teleport_door(int i,C3D_FVec *eye,float *yaw,float *pitch,bool *flying) {
    if (inside) exit_door(active_door);
    const RwDoor *d=&pack.door[i];
    osk_player_place(&player,d->outside_spawn,d->outside_spawn[5]);
    *yaw=d->outside_spawn[5]; *pitch=0; *flying=false;
    *eye=FVec3_New(player.pos[0],player.pos[1],player.pos[2]+112);
}
static void reset_street(C3D_FVec *eye,float *yaw,float *pitch,bool *flying,bool bridge) {
    if (inside) { unload_room(); inside=false; active_door=-1; }
    if (cur_region!=river_region && !switch_region(river_region)) return;
    if (solitude) {
        // SolitudeWorld markers: gate square, Castle Dour and bards' street.
        city_detail=2; city_fast=city_slow=0;
        static const float starts[][4]={
            {-64699,104527,-8409,1.14f},
            {-61192,109273,-7936,-2.30f},
            {-55012,105605,-8704,2.60f}
        };
        city_view=bridge?(city_view+1)%3:0;
        const float *s=starts[city_view];
        *yaw=s[3]; *pitch=.035f; *flying=false;
        float feet[]={s[0],s[1],s[2]+12};
        osk_player_place(&player,feet,*yaw);
        *eye=FVec3_New(feet[0],feet[1],feet[2]+112);
        record(city_view==0?"Solitude: gate":city_view==1?"Solitude: Castle Dour":"Solitude: bards",false);
        return;
    }
    eye->x=bridge ? 24500:21300;
    eye->y=bridge ? -40000:-45420;
    *yaw=bridge ? -1.55f:.82f; *pitch=bridge ? -.18f:-.07f;
    int ground=rw_floor(floor_map,eye->x,eye->y);
    *flying=ground==RW_BLOCKED;
    eye->z=*flying ? 150:ground+112;
    float feet[]={eye->x,eye->y,eye->z-110};
    osk_player_place(&player,feet,*yaw);
}

static Slot *find_slot(int p) {
    for (int i=0;i<RW_SLOTS;++i) if (slots[i].page==p) return slots+i;
    return NULL;
}

// Reserve the slot after the previous frame completes and before drawing.
// Incomplete slots always use the resident LOD, so the GPU cannot reference
// the slot while we fill it after submitting the frame.
static Slot *reserve_page(C3D_FVec eye) {
    float best[RW_SLOTS];
    for (int i=0;i<RW_SLOTS;++i) { best[i]=1e20f; target_pages[i]=-1; }
    for (int p=0;p<RW_PAGES;++p) {
        if (!pack.pages[p].detail.size || failed_page[p]) continue;
        float x=rw_x(p)-eye.x,y=rw_y(p)-eye.y;
        float d=(x*x+y*y)*(find_slot(p) ? .88f:1.f);
        for (int i=0;i<RW_SLOTS;++i) if (d<best[i]) {
            for (int j=RW_SLOTS-1;j>i;--j) { best[j]=best[j-1]; target_pages[j]=target_pages[j-1]; }
            best[i]=d; target_pages[i]=p; break;
        }
    }
    Slot *pending=NULL;
    resident=0;
    for (int i=0;i<RW_SLOTS;++i) {
        int p=target_pages[i];
        if (p<0) continue;
        Slot *s=find_slot(p);
        if (s && s->loaded==pack.pages[p].detail.size) { ++resident; continue; }
        if (pending) continue;
        if (!s) {
            for (int j=0;j<RW_SLOTS;++j) {
                bool wanted=false;
                for (int k=0;k<RW_SLOTS;++k) if (target_pages[k]==slots[j].page) wanted=true;
                if (!wanted || slots[j].page<0) { s=slots+j; break; }
            }
            if (!s) continue;
            // RW_SLOT_SIZE is a validation ceiling, not a per-page reservation.
            clusters_clear(&s->clusters);
            if (s->data) linearFree(s->data);
            s->data=linearAlloc(pack.pages[p].detail.size);
            if (!s->data && warm.returning) {
                warm_cancel();
                s->data=linearAlloc(pack.pages[p].detail.size);
            }
            if (!s->data) {
                s->page=-1; s->loaded=0;
                record("Detail allocation failed; retrying next frame",false);
                break;
            }
            s->page=p; s->loaded=0;
        }
        pending=s;
    }
    return pending;
}

static void stream(Slot *pending,u32 limit) {
    if (!pending) return;
    RwRange range=pack.pages[pending->page].detail;
    u32 chunk=range.size-pending->loaded;
    if (chunk>limit) chunk=limit;
    bool ok=true;
    if (reading!=pending->page || !pending->loaded)
        ok=!fseek(file,range.offset+pending->loaded,SEEK_SET);
    reading=pending->page;
    if (ok) ok=fread(pending->data+pending->loaded,1,chunk,file)==chunk;
    if (ok) {
        GSPGPU_FlushDataCache(pending->data+pending->loaded,chunk);
        pending->loaded+=chunk;
    }
    if (ok && pending->loaded==range.size) {
        ok=validate(pending->data,range);
        if (ok) {
            clusters_begin(&pending->clusters,pending->data,range);
            ++swaps;
        }
    }
    if (!ok) {
        char error[96];
        snprintf(error,sizeof(error),"Page %d failed at %lu/%lu: using distant mesh",pending->page,
                 (unsigned long)pending->loaded,(unsigned long)range.size);
        failed_page[pending->page]=true;
        linearFree(pending->data);
        pending->data=NULL;
        pending->page=-1;
        record(error,false);
    }
}

static Camera camera(C3D_FVec eye,float yaw,float pitch) {
    Camera c={.eye=eye};
    c.forward=FVec3_New(sinf(yaw)*cosf(pitch),cosf(yaw)*cosf(pitch),sinf(pitch));
    c.right=FVec3_New(cosf(yaw),-sinf(yaw),0);
    c.up=FVec3_Cross(c.right,c.forward);
    C3D_Mtx proj,view;
    Mtx_PerspTilt(&proj,C3D_AngleFromDegrees(65),C3D_AspectRatioTop,near_z,far_z,false);
    Mtx_LookAt(&view,eye,FVec3_Add(eye,FVec3_Scale(c.forward,256)),c.up,false);
    Mtx_Multiply(&c.matrix,&proj,&view);
    return c;
}

static bool visible(const Camera *cam,const RwDraw *d,float limit) {
    C3D_FVec v=FVec3_Subtract(FVec3_New(d->center[0],d->center[1],d->center[2]),cam->eye);
    float z=FVec3_Dot(v,cam->forward), r=d->radius;
    return z+r>=near_z && z-r<limit && fabsf(FVec3_Dot(v,cam->right))<1.064f*z+1.47f*r &&
           fabsf(FVec3_Dot(v,cam->up))<.638f*z+1.19f*r;
}

static void npc_mat_mul(const float a[12],const float b[12],float o[12]) {
    for (int r=0;r<3;++r) {
        for (int c=0;c<4;++c) {
            o[r*4+c]=a[r*4]*b[c]+a[r*4+1]*b[4+c]+a[r*4+2]*b[8+c]+(c==3?a[r*4+3]:0.f);
        }
    }
}
static void npc_ground(NpcState *s) {
    int g=rw_floor(floor_map,s->x,s->y);
    if (g!=RW_BLOCKED) s->z=(float)g;
    else if (s->z<-1e5f) s->z=-30.f;
}
static void npc_update(float dt) {
    if (cur_region!=river_region) return; // outdoor townsfolk live in Riverwood
    for (int i=0;i<NPC_COUNT;++i) {
        NpcState *s=&npc_states[i];
        if (s->speed<=0) {
            s->x=s->ax; s->y=s->ay; s->walking=false;
            if (s->z<-1e5f) { npc_ground(s); s->yaw=atan2f(s->bx-s->ax,s->by-s->ay); }
            s->anim_t+=dt;
            continue;
        }
        if (s->z<-1e5f) {
            s->x=s->ax; s->y=s->ay; npc_ground(s);
            float dx=(s->to_b?s->bx:s->ax)-s->x,dy=(s->to_b?s->by:s->ay)-s->y;
            s->yaw=atan2f(dx,dy);
        }
        if (s->walking) {
            float tx=s->to_b?s->bx:s->ax,ty=s->to_b?s->by:s->ay;
            float dx=tx-s->x,dy=ty-s->y,dist=sqrtf(dx*dx+dy*dy);
            float desired=atan2f(dx,dy);
            float diff=atan2f(sinf(desired-s->yaw),cosf(desired-s->yaw));
            s->yaw+=diff*fminf(1.f,dt*7.f);
            float step=s->speed*dt;
            s->anim_t+=dt;
            if (dist<=step+1.f) {
                s->x=tx; s->y=ty; npc_ground(s);
                s->walking=false; s->wait=s->to_b?s->dwell_b:s->dwell_a; s->to_b=!s->to_b;
            } else {
                s->x+=dx/dist*step; s->y+=dy/dist*step; npc_ground(s);
            }
        } else {
            s->wait-=dt; s->anim_t+=dt;
            if (s->wait<=0) { s->walking=true; s->anim_t=0; }
        }
    }
}
static bool interior_floor_at(float x,float y,float zref) {
    if (!worlds[inside]) return false;
    float origin[3]={x,y,zref+60.f},dir[3]={0,0,-1};
    OskRayHit hit;
    if (!osk_collision_raycast(worlds[inside],origin,dir,160.f,&hit)) return false;
    return hit.normal[2]>0.5f && fabsf(hit.point[2]-zref)<70.f;
}
static void npc_collide_player(void) {
    if (inside) {
        for (int i=0;i<INPC_COUNT;++i) {
            InpcState *s=&inpc_states[i];
            if (strcmp(s->room,current_room)) continue;
            float dx=player.pos[0]-s->x,dy=player.pos[1]-s->y;
            float d2=dx*dx+dy*dy;
            if (d2>=18.f*18.f || fabsf(player.pos[2]-s->z)>90.f) continue;
            float d=sqrtf(d2);
            if (d<0.01f) { dx=1.f; dy=0.f; d=1.f; }
            float push=(18.f-d)/d;
            float nx=player.pos[0]+dx*push,ny=player.pos[1]+dy*push;
            if (interior_floor_at(nx,ny,player.pos[2])) {
                player.pos[0]=nx; player.pos[1]=ny;
                memcpy(player.prev_pos,player.pos,sizeof(player.pos));
                player.vel[0]=player.vel[1]=0;
            }
        }
        return;
    }
    if (cur_region!=river_region) return;
    for (int i=0;i<NPC_COUNT;++i) {
        NpcState *s=&npc_states[i];
        float dx=player.pos[0]-s->x,dy=player.pos[1]-s->y;
        float d2=dx*dx+dy*dy;
        if (d2>=18.f*18.f || fabsf(player.pos[2]-s->z)>90.f) continue;
        float d=sqrtf(d2);
        if (d<0.01f) { dx=1.f; dy=0.f; d=1.f; }
        float push=(18.f-d)/d;
        float nx=player.pos[0]+dx*push,ny=player.pos[1]+dy*push;
        if (rw_floor(floor_map,nx,ny)!=RW_BLOCKED) {
            player.pos[0]=nx; player.pos[1]=ny;
            memcpy(player.prev_pos,player.pos,sizeof(player.pos));
            player.vel[0]=player.vel[1]=0;
        }
    }
}
static const char *npc_ascii_name(int di) {
    if (di>=0 && di<NPC_COUNT) return npc_states[di].name;
    if (di>=NPC_COUNT && di<DLG_COUNT) return inpc_states[di-NPC_COUNT].name;
    return "?";
}
#include "refine.inc"
static bool npc_draw_desc(int di,int *model,float *x,float *y,float *z,float *yaw,float *anim,bool *walking) {
    if (di>=0 && di<NPC_COUNT) {
        NpcState *s=&npc_states[di];
        if (s->z<-1e5f) return false;
        *model=s->model; *x=s->x; *y=s->y; *z=s->z; *yaw=s->yaw; *anim=s->anim_t; *walking=s->walking;
        return true;
    }
    if (di>=NPC_COUNT && di<DLG_COUNT) {
        InpcState *s=&inpc_states[di-NPC_COUNT];
        *model=s->model; *x=s->x; *y=s->y; *z=s->z; *yaw=s->yaw; *anim=s->anim_t; *walking=false;
        return true;
    }
    return false;
}
static void inpc_update(float dt) {
    if (!inside) return;
    for (int i=0;i<INPC_COUNT;++i)
        if (!strcmp(inpc_states[i].room,current_room)) inpc_states[i].anim_t+=dt;
}
static void draw_npcs(const Camera *cam) {
    if (!npc_ok || !npc_model_count) return;
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_FogGasMode(mist?GPU_FOG:GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    bind_program(use_maps?&surface:&solid,&cam->matrix);
    static OskAnimPose pose;
    static OskAnimMat34 bm[OSK_ANIM_MAX_BONES];
    static float pm[256][12];
    int order[DLG_COUNT],order_count=0;
    for (int di=0;di<DLG_COUNT;++di) {
        if (inside) {
            if (di<NPC_COUNT || strcmp(inpc_states[di-NPC_COUNT].room,current_room)) continue;
        } else if (di>=NPC_COUNT) continue;
        order[order_count++]=di;
    }
    if (dlg.mode!=DLG_NONE && dlg.npc>=0) {
        int found=-1;
        for (int k=0;k<order_count;++k) if (order[k]==dlg.npc) { found=k; break; }
        if (found>0) {
            int tmp=order[found];
            for (int k=found;k>0;--k) order[k]=order[k-1];
            order[0]=tmp;
        }
    }
    float far_limit=inside?1400.f:900.f;
    int target=-1;
    float best=96.f*96.f;
    if (pe_ready && pe_mode && use_maps && !pe_pause) {
        for (int i=0;i<order_count;++i) {
            int di=order[i],m; float x,y,z,a,t; bool walking;
            if (!npc_draw_desc(di,&m,&x,&y,&z,&a,&t,&walking)) continue;
            C3D_FVec d=FVec3_New(x-cam->eye.x,y-cam->eye.y,z+121-cam->eye.z);
            float dist=FVec3_Dot(d,d);
            if (dist<best && FVec3_Dot(d,cam->forward)>0) { best=dist; target=di; }
        }
    }
    pe_faces=0;
    int slot=0;
    for (int oi=0;oi<order_count;++oi) {
        int di=order[oi],model;
        float nx,ny,nz,nyaw,nanim; bool nwalking;
        if (!npc_draw_desc(di,&model,&nx,&ny,&nz,&nyaw,&nanim,&nwalking)) continue;
        if (npc_map_count) {
            float dx=nx-cam->eye.x,dy=ny-cam->eye.y;
            model=di+(dx*dx+dy*dy>185.f*185.f?DLG_COUNT:0);
        }
        if (model<0 || (u32)model>=npc_model_count) continue;
        const NpcView *v=&npc_views[model];
        float cy=cosf(nyaw),sy=sinf(nyaw);
        float cx=v->desc->center[0],cyy=v->desc->center[1],cz=v->desc->center[2];
        float wcx=cy*cx+sy*cyy+nx, wcy=-sy*cx+cy*cyy+ny, wcz=cz+nz;
        float r=v->desc->radius+8.f;
        C3D_FVec to=FVec3_New(wcx-cam->eye.x,wcy-cam->eye.y,wcz-cam->eye.z);
        float fz=FVec3_Dot(to,cam->forward);
        if (fz+r<near_z || fz-r>far_limit) continue;
        if (fabsf(FVec3_Dot(to,cam->right))>1.08f*fz+1.5f*r) continue;
        if (fabsf(FVec3_Dot(to,cam->up))>.66f*fz+1.25f*r) continue;
        if (slot>=4) break;
        RwVertex *base=npc_scratch+(size_t)slot*npc_scratch_count;
        ++slot;
        u32 rig=v->desc->rig;
        osk_anim_pose_bind(&npc_skels[rig],&pose);
        if (nwalking) {
            float tt=osk_anim_time(&npc_walks[rig],nanim,1);
            osk_anim_sample(&npc_walks[rig],tt,&pose);
        } else {
            float tt=osk_anim_time(&npc_idles[rig],nanim,1);
            osk_anim_sample(&npc_idles[rig],tt,&pose);
        }
        osk_anim_model_matrices(&npc_skels[rig],&pose,bm);
        for (u32 i=0;i<v->desc->palette_count;++i) {
            npc_mat_mul(bm[v->palette[i].bone],v->palette[i].inv_bind,pm[i]);
        }
        u32 soff=0,boff[64];
        u32 nb=v->desc->batch_count<64?v->desc->batch_count:64;
        for (u32 bi=0;bi<nb;++bi) {
            const NpcBatch *b=&v->batches[bi];
            boff[bi]=0xFFFFFFFFu;
            if (!b->icount || !b->vcount || b->vstart+b->vcount>v->desc->vertex_count) continue;
            if (soff&3u) soff=(soff+3u)&~3u;
            if ((size_t)soff+b->vcount>npc_scratch_count) continue;
            boff[bi]=soff;
            for (u32 j=0;j<b->vcount;++j) {
                const NpcVert *nv=&v->verts[b->vstart+j];
                float px=0,py=0,pz=0;
                for (int k=0;k<4;++k) {
                    u32 w=nv->weight[k];
                    if (!w) continue;
                    u32 bone=nv->bone[k];
                    if (bone>=v->desc->palette_count) continue;
                    const float *m=pm[bone];
                    float wf=(float)w*(1.f/255.f);
                    px+=wf*(m[0]*nv->xyz[0]+m[1]*nv->xyz[1]+m[2]*nv->xyz[2]+m[3]);
                    py+=wf*(m[4]*nv->xyz[0]+m[5]*nv->xyz[1]+m[6]*nv->xyz[2]+m[7]);
                    pz+=wf*(m[8]*nv->xyz[0]+m[9]*nv->xyz[1]+m[10]*nv->xyz[2]+m[11]);
                }
                RwVertex *out=&base[soff+j];
                out->xyz[0]=cy*px+sy*py+nx;
                out->xyz[1]=-sy*px+cy*py+ny;
                out->xyz[2]=pz+nz;
                out->rgba[0]=nv->rgba[0]*(1.f/255.f);
                out->rgba[1]=nv->rgba[1]*(1.f/255.f);
                out->rgba[2]=nv->rgba[2]*(1.f/255.f);
                out->rgba[3]=1.f;
            }
            soff+=b->vcount;
        }
        if (!soff) continue;
        GSPGPU_FlushDataCache(base,soff*sizeof(RwVertex));
        for (u32 bi=0;bi<nb;++bi) {
            const NpcBatch *b=&v->batches[bi];
            if (boff[bi]==0xFFFFFFFFu) continue;
            u32 off=boff[bi];
            if (di==target && bi==pe[di].batch) {
                draw_patch(di,base+off,v->uvs+b->vstart*2,b,&cam->matrix);
                continue;
            }
            buffers(base+off,use_maps?v->uvs+b->vstart*2:NULL);
            if (active==&surface) C3D_TexBind(0,(npc_map_count?npc_maps:tex)+b->texture);
            C3D_AlphaTest(active==&surface && b->cutoff!=0,GPU_GEQUAL,b->cutoff);
            C3D_DrawElements(GPU_TRIANGLES,b->icount,C3D_UNSIGNED_SHORT,v->indices+b->istart);
            ++calls; triangles+=b->icount/3;
        }
    }
    C3D_AlphaTest(false,GPU_ALWAYS,0);
}

#include "coarse.h"

static void draw_range(const Camera *cam,u8 *data,RwRange range,float limit,bool distant_land,
                       const ClusterCache *cache) {
    const ClusterBox *next=cache && cache->done==cache->total ? cache->boxes:NULL;
    for (u32 i=0;i<range.draws;++i) {
        RwDraw *d=(RwDraw *)data;
        data+=d->length;
        const ClusterBox *boxes=next;
        if (next) next+=(d->indices+RW_CLUSTER_INDICES-1)/RW_CLUSTER_INDICES;
        if (!visible(cam,d,limit)) continue;
        const RwVertex *v=(const RwVertex *)(d+1);
        const float *uv=(const float *)(v+d->vertices);
        const u16 *indices=(const u16 *)(uv+2*d->vertices);
        u32 count=d->indices;
        if (distant_land && d->vertices==17*17) {
            indices=coarse;
            count=coarse_count;
        }
        bool bound=false;
        u32 start=0;
        while (start<count) {
            u32 end=count;
            if (boxes && extra_splits<RW_SPLIT_LIMIT) {
                while (start<count && !cluster_visible(boxes+start/RW_CLUSTER_INDICES)) {
                    u32 left=count-start;
                    culled_tris+=(left<RW_CLUSTER_INDICES?left:RW_CLUSTER_INDICES)/3;
                    start+=RW_CLUSTER_INDICES;
                }
                if (start>=count) break;
                end=start+RW_CLUSTER_INDICES;
                while (end<count && cluster_visible(boxes+end/RW_CLUSTER_INDICES)) end+=RW_CLUSTER_INDICES;
                if (end>count) end=count;
            }
            if (!bound) {
                buffers(v,uv);
                if (active==&surface) C3D_TexBind(0,tex+d->texture);
                C3D_AlphaTest(active==&surface && d->cutoff!=0,GPU_GEQUAL,d->cutoff);
                bound=true;
            } else ++extra_splits;
            C3D_DrawElements(GPU_TRIANGLES,end-start,C3D_UNSIGNED_SHORT,indices+start);
            calls++;
            triangles+=(end-start)/3;
            start=end;
        }
    }
}

// Keep the full streaming cache. Only change the draw tier, with hysteresis
// so that a single expensive frame can't switch a street back and forth.
static void city_budget(void) {
    float ms=C3D_GetDrawingTime();
    city_slow=ms>31.f ? city_slow+1:0;
    city_fast=ms>0 && ms<19.f && resident==RW_SLOTS ? city_fast+1:0;
    if (city_slow>=4 && city_detail>1) {
        --city_detail; city_slow=0;
    } else if (city_fast>=60 && city_detail<RW_SLOTS) {
        ++city_detail; city_fast=0;
    }
}
static bool detail_visible(int p,const Slot *s) {
    if (!s || s->loaded!=pack.pages[p].detail.size) return false;
    if (!solitude) return true;
    for (unsigned j=0;j<city_detail;++j) if (target_pages[j]==p) return true;
    return false;
}
static void landscape(const Camera *cam) {
    clusters_view(cam->eye,cam->forward,cam->right,cam->up);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_ALL);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    C3D_FogGasMode(mist && !inside ? GPU_FOG : GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    if (inside) {
        if (room_mesh) {
            bind_program(use_maps ? &surface:&solid,&cam->matrix);
            draw_range(cam,room_mesh,room_range,7400,false,&room_clusters);
            C3D_AlphaTest(false,GPU_ALWAYS,0);
        }
        return;
    }
    bind_program(&solid,&cam->matrix);
    for (int p=0;p<RW_PAGES;++p) {
        RwPage *pg=pack.pages+p;
        Slot *s=find_slot(p);
        if (!detail_visible(p,s))
            draw_range(cam,low[p],pg->distant,5600,false,NULL);
    }
    if (use_maps) bind_program(&surface,&cam->matrix);
    for (int p=0;p<RW_PAGES;++p) {
        RwPage *pg=pack.pages+p;
        float dx=rw_x(p)-cam->eye.x,dy=rw_y(p)-cam->eye.y;
        draw_range(cam,land[p],pg->land,6400,dx*dx+dy*dy>3600.f*3600.f,NULL);
        Slot *s=find_slot(p);
        if (detail_visible(p,s))
            draw_range(cam,s->data,pg->detail,7400,false,&s->clusters);
    }
    C3D_AlphaTest(false,GPU_ALWAYS,0);
}

enum { RINGS=5, SEGMENTS=32, SKY_COUNT=(RINGS-1)*SEGMENTS*6+SEGMENTS*3,
       GRID=12, SURFACE=(GRID+1)*(GRID+1), WATER_INDICES=GRID*GRID*6 };
static RwVertex *sky, *waves;
static u16 *wave_indices;
static int wave_count[RW_PAGES];
static float phase[RW_PAGES][SURFACE][4];
#include "horizon.inc"
static C3D_Tex clouds,water_tex;
static float *sky_uv,*water_uv;
static float depth_mix[RW_PAGES][SURFACE];

static bool load_backdrop(C3D_Tex *texture,const char *name,int w,int h,bool repeat_y) {
    FILE *f=open_data_file(name,"rb");
    if (!f) return false;
    bool ok=C3D_TexInit(texture,w,h,GPU_RGB565);
    if (ok && fread(texture->data,w*h*2,1,f)!=1) {
        C3D_TexDelete(texture); memset(texture,0,sizeof(*texture)); ok=false;
    }
    fclose(f);
    if (ok) {
        C3D_TexSetFilter(texture,GPU_LINEAR,GPU_LINEAR);
        C3D_TexSetWrap(texture,GPU_REPEAT,repeat_y?GPU_REPEAT:GPU_CLAMP_TO_EDGE);
        C3D_TexFlush(texture);
        record(name,false);
    }
    return ok;
}

static void build_water(int p) {
    // A linear triangle cannot dip below its lowest vertex. Include all
    // LAND samples touched by a water quad, rounding outwards at both ends.
    float water_z=pack.pages[p].water;
    const RwVertex *ground=(const RwVertex *)(land[p]+sizeof(RwDraw));
    u16 *idx=wave_indices+p*WATER_INDICES;
    int n=0;
    for (int y=0;y<GRID;++y) for (int x=0;x<GRID;++x) {
        bool wet=false;
        for (int j=y*16/GRID;j<=((y+1)*16+GRID-1)/GRID;++j)
            for (int i=x*16/GRID;i<=((x+1)*16+GRID-1)/GRID;++i)
                if (ground[j*17+i].xyz[2]<=water_z+1) wet=true;
        if (!wet) continue;
        int a=y*(GRID+1)+x, b=a+GRID+1;
        idx[n++]=a; idx[n++]=a+1; idx[n++]=b;
        idx[n++]=b; idx[n++]=a+1; idx[n++]=b+1;
    }
    wave_count[p]=n;
    for (int y=0;y<=GRID;++y) for (int x=0;x<=GRID;++x) {
        int i=y*(GRID+1)+x;
        float wx=rw_origin_x+(rw_col(p)*GRID+x)*(2048.f/GRID);
        float wy=rw_origin_y+(rw_row(p)*GRID+y)*(2048.f/GRID);
        waves[p*SURFACE+i]=(RwVertex){{wx,wy,water_z},{0}};
        int gx=(x*16+GRID/2)/GRID,gy=(y*16+GRID/2)/GRID;
        depth_mix[p][i]=fminf(1.f,fmaxf(0.f,(water_z-ground[gy*17+gx].xyz[2])/180.f));
        float a=wx*.012f+wy*.009f,b=wx*.006f-wy*.015f;
        float *s=phase[p][i];
        s[0]=.026f*sinf(a); s[1]=-.026f*cosf(a);
        s[2]=.017f*sinf(b); s[3]=.017f*cosf(b);
    }
}

static bool environment(void) {
    coarse=linearAlloc(16*16*6*sizeof(*coarse));
    if (!coarse) return false;
    build_coarse();
    FogLut_Exp(&fog,.000112f,2.0f,near_z,7800.f);
    C3D_FogLutBind(&fog);
    C3D_FogColor(0xe3cbae);
    if (basic_video) return true;
    sky=linearAlloc(SKY_COUNT*sizeof(*sky));
    waves=linearAlloc(RW_PAGES*SURFACE*sizeof(*waves));
    wave_indices=linearAlloc(RW_PAGES*WATER_INDICES*sizeof(*wave_indices));
    if (!sky || !waves || !wave_indices) return false;
    if (fx_video) horizon_load();
    // Keep the Test 29 atlas layout but sample the nearest view on unit 0.
    hz_blend=false;
    if (hz_points && load_backdrop(&hz_colour,"ridge29.bin",1024,1024,false)) {
        C3D_TexSetWrap(&hz_colour,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
    }
    if (load_backdrop(&clouds,"clouds26.bin",1024,512,false))
        sky_uv=linearAlloc(SKY_COUNT*2*sizeof(float));
    if (load_backdrop(&water_tex,"water25.bin",128,128,true))
        water_uv=linearAlloc(RW_PAGES*SURFACE*2*sizeof(float));
    static const float z[]={-1.3f,-.04f,.18f,.72f,1.5707963f};
    static const float rgb[][3]={{.57f,.68f,.78f},{.74f,.83f,.91f},{.49f,.69f,.86f},
                                {.26f,.48f,.73f},{.12f,.29f,.55f}};
    int count=0;
    for (int r=0;r<RINGS-1;++r) for (int i=0;i<SEGMENTS;++i) {
        static const int corners[]={0,1,2,2,1,3};
        for (int k=0;k<6;++k) {
            int j=r+corners[k]/2;
            float a=(i+corners[k]%2)*2*M_PI/SEGMENTS;
            if (sky_uv) {
                sky_uv[count*2]=a/(2*M_PI);
                sky_uv[count*2+1]=.5f-z[j]/M_PI;
            }
            sky[count++]=(RwVertex){{4000*cosf(a)*cosf(z[j]),4000*sinf(a)*cosf(z[j]),4000*sinf(z[j])},
                                     {rgb[j][0],rgb[j][1],rgb[j][2],1}};
        }
    }
    C3D_FVec sun=FVec3_Scale(FVec3_Normalize(FVec3_New(RW_SUN_X,RW_SUN_Y,RW_SUN_Z)),3600);
    C3D_FVec axis=FVec3_Normalize(FVec3_Cross(sun,FVec3_New(0,0,1)));
    C3D_FVec up=FVec3_Normalize(FVec3_Cross(axis,sun));
    for (int i=0;i<SEGMENTS;++i) for (int j=0;j<3;++j) {
        float a=(i+j-1)*2*M_PI/SEGMENTS, radius=j ? 128:0;
        C3D_FVec p=FVec3_Add(sun,FVec3_Add(FVec3_Scale(axis,radius*cosf(a)),FVec3_Scale(up,radius*sinf(a))));
        sky[count++]=(RwVertex){{p.x,p.y,p.z},{1,.98f,j ? .78f:1,1}};
    }
    GSPGPU_FlushDataCache(sky,count*sizeof(*sky));
    if (sky_uv) GSPGPU_FlushDataCache(sky_uv,2*count*sizeof(float));
    env_built=true;
    rebuild_water();
    return true;
}

// Rebuild the per-page wave grids after a region switch. Pages whose water
// plane is missing keep wave_count 0 and are skipped by draw_river.
static void rebuild_water(void) {
    for (int p=0;p<RW_PAGES;++p) {
        wave_count[p]=0;
        if (pack.pages[p].wet && land[p] && ((const RwDraw *)land[p])->vertices==17*17)
            build_water(p);
    }
    if (wave_indices) GSPGPU_FlushDataCache(wave_indices,RW_PAGES*WATER_INDICES*sizeof(*wave_indices));
}

static void draw_sky(const Camera *cam) {
    C3D_Mtx sky_matrix=cam->matrix;
    Mtx_Translate(&sky_matrix,cam->eye.x,cam->eye.y,cam->eye.z,true);
    bool textured=sky_uv && use_maps;
    bind_program(textured?&mapped:&solid,&sky_matrix);
    C3D_FogGasMode(GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_ONE,GPU_ZERO,GPU_ONE,GPU_ZERO);
    if (textured) {
        C3D_TexBind(0,&clouds);
        C3D_TexEnv *env=C3D_GetTexEnv(0);
        C3D_TexEnvSrc(env,C3D_Both,GPU_TEXTURE0,0,0);
        C3D_TexEnvFunc(env,C3D_Both,GPU_REPLACE);
        buffers(sky,sky_uv);
        C3D_DrawArrays(GPU_TRIANGLES,0,SKY_COUNT-SEGMENTS*3);
        bind_program(&solid,&sky_matrix);
        buffers(sky,NULL);
        C3D_DrawArrays(GPU_TRIANGLES,SKY_COUNT-SEGMENTS*3,SEGMENTS*3);
        calls+=2;
    } else {
        buffers(sky,NULL);
        C3D_DrawArrays(GPU_TRIANGLES,0,SKY_COUNT);
        ++calls;
    }
    triangles+=SKY_COUNT/3;
}

static void draw_river(const Camera *cam,float time) {
    if (!have_water) return;
    float c1=cosf(time*1.7f),s1=sinf(time*1.7f),c2=cosf(time*1.1f),s2=sinf(time*1.1f);
    bool textured=water_uv && use_maps && ripples;
    float flow_x=fmodf(time*.035f,1.f),flow_y=fmodf(time*.087f,1.f);
    bind_program(textured?&mapped:&solid,&cam->matrix);
    if (textured) C3D_TexBind(0,&water_tex);
    C3D_DepthTest(true,GPU_GREATER,GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
    for (int p=0;p<RW_PAGES;++p) {
        if (!wave_count[p]) continue;
        float water_z=pack.pages[p].water;
        RwDraw box={.center={rw_x(p),rw_y(p),water_z},.radius=1450};
        if (!visible(cam,&box,4100)) continue;
        RwVertex *v=waves+p*SURFACE;
        float *uv=textured ? water_uv+2*p*SURFACE : NULL;
        // World-space phases are identical on shared edges. A fixed water
        // plane keeps the shoreline stable; only the vertex colors move.
        float dz=fabsf(cam->eye.z-water_z);
        for (int i=0;i<SURFACE;++i) {
            float dx=v[i].xyz[0]-cam->eye.x, dy=v[i].xyz[1]-cam->eye.y;
            float inv=1.f/sqrtf(dx*dx+dy*dy+dz*dz+1);
            float grazing=1-dz*inv;
            float tint=grazing*grazing;
            const float *s=phase[p][i];
            float wave=ripples ? s[0]*c1+s[1]*s1+s[2]*c2+s[3]*s2:0;
            v[i].rgba[0]=.10f+.28f*tint+wave;
            v[i].rgba[1]=.31f+.24f*tint+wave;
            v[i].rgba[2]=.37f+.31f*tint+wave;
            v[i].rgba[3]=.58f+.30f*tint;
            if (textured) {
                float deep=depth_mix[p][i], foam=(1-deep)*(.11f+wave);
                float sparkle=fmaxf(0.f,(RW_SUN_X*dx+RW_SUN_Y*dy)*inv-.45f);
                sparkle*=sparkle*9.f;
                v[i].rgba[0]=.08f+.47f*tint+foam+sparkle+wave;
                v[i].rgba[1]=.47f+.35f*tint-.13f*deep+foam+sparkle+wave;
                v[i].rgba[2]=.53f+.38f*tint-.08f*deep+foam+sparkle+wave;
                v[i].rgba[3]=.48f+.31f*tint+.15f*deep;
                uv[2*i]=v[i].xyz[0]*(1.f/730.f)-flow_x+wave*.32f;
                uv[2*i+1]=v[i].xyz[1]*(1.f/530.f)+flow_y+wave*.21f;
            }
        }
        GSPGPU_FlushDataCache(v,SURFACE*sizeof(*v));
        if (uv) GSPGPU_FlushDataCache(uv,2*SURFACE*sizeof(float));
        buffers(v,uv);
        C3D_DrawElements(GPU_TRIANGLES,wave_count[p],C3D_UNSIGNED_SHORT,wave_indices+p*WATER_INDICES);
        ++calls; triangles+=wave_count[p]/3;
    }
}

// ---- UI overlay: 256-glyph Windows-1251 font, dialogue panels, NPC prompt ----
enum { UI_W=400, UI_H=240, UI_MAX_GLYPHS=1024, UI_MAX_SOLIDS=64,
       UI_PANEL_Y=52, UI_TEXT_Y=83, UI_LINE_STEP=17, UI_FOOTER_Y=214,
       UI_TEXT_X=20, UI_TEXT_W=352, UI_MENU_X=34, UI_MENU_W=344 };
static C3D_Tex font_tex;
static bool font_ok;
static RwVertex *ui_text_v, *ui_solid_v;
static float *ui_text_uv;
static u16 *ui_indices;
static size_t ui_glyphs, ui_solids;

static bool init_ui(void) {
    int aw=g_font_atlas_w, ah=g_font_atlas_h;
    size_t pixels=(size_t)aw*(size_t)ah;
    if (!C3D_TexInit(&font_tex,g_font_atlas_w,g_font_atlas_h,GPU_RGBA8)) return false;
    u8 *tiled=linearAlloc(pixels*4);
    if (!tiled) { C3D_TexDelete(&font_tex); return false; }
    // PICA200 RGBA8 layout: 8x8 tiles, Morton order inside each tile.
    static const u8 mx[8]={0,1,4,5,16,17,20,21};
    static const u8 my[8]={0,2,8,10,32,34,40,42};
    int tiles_w=aw/8;
    for (int y=0;y<ah;++y) for (int x=0;x<aw;++x) {
        size_t src=(size_t)y*(size_t)aw+(size_t)x;
        u8 packed=g_font_4bpp[src>>1];
        u8 a=(src&1)?(packed&15):(packed>>4);
        size_t tile=(size_t)(y/8)*(size_t)tiles_w+(size_t)(x/8);
        size_t dst=tile*64+mx[x&7]+my[y&7];
        u8 *p=tiled+dst*4;
        p[0]=(u8)(a*17); p[1]=p[2]=p[3]=255; // PICA200 RGBA8 is stored A,B,G,R
    }
    GSPGPU_FlushDataCache(tiled,pixels*4);
    C3D_TexLoadImage(&font_tex,tiled,GPU_TEXFACE_2D,0);
    C3D_TexFlush(&font_tex);
    linearFree(tiled);
    C3D_TexSetFilter(&font_tex,GPU_LINEAR,GPU_LINEAR);
    C3D_TexSetWrap(&font_tex,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
    font_ok=true;
    ui_text_v=linearAlloc(UI_MAX_GLYPHS*4*sizeof(RwVertex));
    ui_text_uv=linearAlloc(UI_MAX_GLYPHS*4*2*sizeof(float));
    ui_solid_v=linearAlloc(UI_MAX_SOLIDS*6*sizeof(RwVertex));
    ui_indices=linearAlloc(UI_MAX_GLYPHS*6*sizeof(u16));
    if (!ui_text_v || !ui_text_uv || !ui_solid_v || !ui_indices) {
        status("UI buffer allocation failed"); return false;
    }
    for (size_t i=0;i<UI_MAX_GLYPHS;++i) {
        u16 *q=ui_indices+i*6; u16 b=(u16)(i*4);
        q[0]=b; q[1]=b+1; q[2]=b+2; q[3]=b; q[4]=b+2; q[5]=b+3;
    }
    GSPGPU_FlushDataCache(ui_indices,UI_MAX_GLYPHS*6*sizeof(u16));
    return true;
}
static void free_ui(void) {
    if (font_ok) C3D_TexDelete(&font_tex);
    font_ok=false;
    if (ui_text_v) linearFree(ui_text_v); ui_text_v=NULL;
    if (ui_text_uv) linearFree(ui_text_uv); ui_text_uv=NULL;
    if (ui_solid_v) linearFree(ui_solid_v); ui_solid_v=NULL;
    if (ui_indices) linearFree(ui_indices); ui_indices=NULL;
}
static void ui_solid(float x,float y,float w,float h,float r,float g,float b,float a) {
    if (ui_solids>=UI_MAX_SOLIDS) return;
    RwVertex *v=ui_solid_v+ui_solids*6; ++ui_solids;
    float x1=x+w,y1=y+h;
    const float col[4]={r,g,b,a};
    for (int k=0;k<6;++k) { v[k].rgba[0]=col[0]; v[k].rgba[1]=col[1]; v[k].rgba[2]=col[2]; v[k].rgba[3]=col[3]; v[k].xyz[2]=0; }
    v[0].xyz[0]=x;  v[0].xyz[1]=y;
    v[1].xyz[0]=x1; v[1].xyz[1]=y;
    v[2].xyz[0]=x1; v[2].xyz[1]=y1;
    v[3].xyz[0]=x;  v[3].xyz[1]=y;
    v[4].xyz[0]=x1; v[4].xyz[1]=y1;
    v[5].xyz[0]=x;  v[5].xyz[1]=y1;
}
static int ui_text_w(const char *s,int len) {
    int w=0;
    for (int i=0;i<len;++i) { u8 c=(u8)s[i]; if (c>=32) w+=g_font_adv[c]; }
    return w;
}
static void ui_text(float x,float y,const char *s,int len,const float c[4]) {
    if (ui_glyphs>=UI_MAX_GLYPHS) return;
    int cols=(int)(g_font_atlas_w/g_font_cell_w);
    float fw=(float)g_font_atlas_w,fh=(float)g_font_atlas_h;
    float px=floorf(x),py=floorf(y),cw=g_font_cell_w,ch=g_font_cell_h;
    for (int i=0;i<len;++i) {
        u8 c8=(u8)s[i];
        if (c8<32) continue;
        int gx=c8%cols,gy=c8/cols;
        size_t base=ui_glyphs*4; ++ui_glyphs;
        RwVertex *v=ui_text_v+base; float *uv=ui_text_uv+base*2;
        float u0=(gx*cw)/fw,v0=1.f-(gy*ch)/fh,u1=((gx+1)*cw)/fw,v1=1.f-((gy+1)*ch)/fh;
        for (int k=0;k<4;++k) { v[k].rgba[0]=c[0]; v[k].rgba[1]=c[1]; v[k].rgba[2]=c[2]; v[k].rgba[3]=c[3]; v[k].xyz[2]=0; }
        v[0].xyz[0]=px;    v[0].xyz[1]=py;
        v[1].xyz[0]=px+cw; v[1].xyz[1]=py;
        v[2].xyz[0]=px+cw; v[2].xyz[1]=py+ch;
        v[3].xyz[0]=px;    v[3].xyz[1]=py+ch;
        uv[0]=u0; uv[1]=v0; uv[2]=u1; uv[3]=v0; uv[4]=u1; uv[5]=v1; uv[6]=u0; uv[7]=v1;
        px+=g_font_adv[c8];
        if (ui_glyphs>=UI_MAX_GLYPHS) return;
    }
}
static int ui_wrap(const char *s,int len,int width,UiLine *out,int max_out) {
    int n=0,start=0;
    while (start<=len) {
        int end=start;
        while (end<len && s[end]!='\n') end++;
        int p=start;
        while (p<end && s[p]==' ') p++;
        if (p>=end) {
            if (start<len || end<len) { if (n<max_out) { out[n].off=(u16)start; out[n].len=0; } n++; }
        } else {
            while (p<end) {
                int line_start=p,line_w=0,last_space=-1,q=p;
                while (q<end) {
                    u8 c=(u8)s[q];
                    int adv=(c>=32)?g_font_adv[c]:0;
                    if (line_w+adv>width && q>line_start) break;
                    line_w+=adv;
                    if (c==' ') last_space=q;
                    q++;
                }
                if (q>=end) {
                    int oe=end;
                    while (oe>line_start && s[oe-1]==' ') oe--;
                    if (oe>line_start) { if (n<max_out) { out[n].off=(u16)line_start; out[n].len=(u16)(oe-line_start); } n++; }
                    p=end;
                } else if (last_space>line_start) {
                    int oe=last_space;
                    while (oe>line_start && s[oe-1]==' ') oe--;
                    if (oe>line_start) { if (n<max_out) { out[n].off=(u16)line_start; out[n].len=(u16)(oe-line_start); } n++; }
                    p=last_space+1;
                    while (p<end && s[p]==' ') p++;
                } else {
                    int oe=q>line_start?q:line_start+1;
                    if (oe>end) oe=end;
                    if (n<max_out) { out[n].off=(u16)line_start; out[n].len=(u16)(oe-line_start); }
                    n++; p=oe;
                }
            }
        }
        if (end>=len) break;
        start=end+1;
        if (start>=len) break;
    }
    return n;
}
static int nearest_talk_npc(void) {
    if (!dlg_ok || !npc_ok) return -1;
    int best=-1; float best_d2=140.f*140.f;
    if (inside) {
        for (int i=0;i<INPC_COUNT;++i) {
            int di=NPC_COUNT+i;
            if ((u32)di>=dlg_npc_count) continue;
            InpcState *s=&inpc_states[i];
            if (strcmp(s->room,current_room)) continue;
            float dx=player.pos[0]-s->x,dy=player.pos[1]-s->y,d2=dx*dx+dy*dy;
            if (d2<best_d2 && fabsf(player.pos[2]-s->z)<110.f) { best=di; best_d2=d2; }
        }
    } else {
        for (int i=0;i<NPC_COUNT;++i) {
            if ((u32)i>=dlg_npc_count) continue;
            NpcState *s=&npc_states[i];
            if (s->z<-1e5f) continue;
            float dx=player.pos[0]-s->x,dy=player.pos[1]-s->y,d2=dx*dx+dy*dy;
            if (d2<best_d2 && fabsf(player.pos[2]-s->z)<110.f) { best=i; best_d2=d2; }
        }
    }
#ifdef RW_CAPTURE
    if (debug_want_npc>=0) {
        float p[3],y,a; bool w; const char *nm=0;
        if (npc_dlg_pos(debug_want_npc,p,&y,&a,&w,&nm)) {
            float dx=player.pos[0]-p[0],dy=player.pos[1]-p[1],d2=dx*dx+dy*dy;
            if (d2<170.f*170.f && fabsf(player.pos[2]-p[2])<110.f) return debug_want_npc;
        }
    }
#endif
    return best;
}
static bool npc_dlg_pos(int di,float p[3],float *yaw,float *anim,bool *walking,const char **name) {
    if (di>=0 && di<NPC_COUNT) {
        NpcState *s=&npc_states[di];
        p[0]=s->x; p[1]=s->y; p[2]=s->z; *yaw=s->yaw; *anim=s->anim_t; *walking=s->walking; *name=s->name;
        return true;
    }
    if (di>=NPC_COUNT && di<DLG_COUNT) {
        InpcState *s=&inpc_states[di-NPC_COUNT];
        p[0]=s->x; p[1]=s->y; p[2]=s->z; *yaw=s->yaw; *anim=s->anim_t; *walking=false; *name=s->name;
        return true;
    }
    return false;
}
// Replaces the ESM text tags used by the selected lines (<Global=RoomCost>).
static int dlg_subst(const char *src,int len,char *dst,int cap) {
    int o=0;
    for (int i=0;i<len && o<cap-1;) {
        if (src[i]=='<') {
            int e=i+1;
            while (e<len && src[e]!='>' && e-i<40) e++;
            if (e<len && src[e]=='>') {
                const char *tag=src+i+1;
                int tl=e-i-1;
                const char *val=0;
                if (tl>7 && !strncmp(tag,"Global=",7)) {
                    char name[32]; int nl=tl-7; if (nl>31) nl=31;
                    memcpy(name,tag+7,nl); name[nl]=0;
                    if (!strcmp(name,"RoomCost")) val="10";
                    else if (!strcmp(name,"InvestAmount")) val="500";
                    else if (!strcmp(name,"CrimeGold")) val="0";
                    else val="0";
                }
                if (val) {
                    while (*val && o<cap-1) dst[o++]=*val++;
                    i=e+1; continue;
                }
            }
        }
        dst[o++]=src[i++];
    }
    dst[o]=0;
    return o;
}
static void dlg_load_chars(const char *src,int len,int width) {
    if (len<0) len=0; if (len>RW_DLG_MAX_RESPONSE) len=RW_DLG_MAX_RESPONSE;
    int total=dlg_subst(src,len,dlg.buf,(int)sizeof(dlg.buf));
    int tl=ui_wrap(dlg.buf,total,width,dlg.lines,DLG_MAX_LINES);
    if (tl>DLG_MAX_LINES) tl=DLG_MAX_LINES;
    if (tl<1) { dlg.lines[0]=(UiLine){0,0}; tl=1; }
    dlg.line_count=tl; dlg.page=0;
    dlg.page_count=(tl+DLG_PAGE_LINES-1)/DLG_PAGE_LINES;
    if (dlg.page_count<1) dlg.page_count=1;
}
static void dlg_load_text(const RwDlgText *r,int width) {
    int n=r->text_len; if (n>RW_DLG_MAX_RESPONSE) n=RW_DLG_MAX_RESPONSE;
    dlg_load_chars(dlg_text+r->text_off,n,width);
}
static bool dlg_trade_entry(void) { return dlg.npc==8 && journal_ok; }
static void dlg_menu_layout(void) {
    const RwDlgNpc *np=&dlg_npcs[dlg.npc];
    dlg_eval.player_cell=dlg_current_cell();
    int vis=0;
    for (u32 i=0;i<np->topic_count && vis<DLG_MAX_TOPICS;++i) {
        const RwDlgTopic *tp=&dlg_topics[np->first_topic+i];
        if (!dlg_eval_topic(&dlg_eval,np,dlg.npc,tp)) continue;
        dlg.topic_map[vis]=(int)i;
        int plen=dlg_subst(dlg_text+tp->prompt_off,tp->prompt_len,dlg.item_prompt[vis],(int)sizeof(dlg.item_prompt[vis]));
        UiLine tmp[16];
        int n=ui_wrap(dlg.item_prompt[vis],plen,UI_MENU_W,tmp,16);
        int show=n<1?1:(n<DLG_MENU_ITEM_LINES?n:DLG_MENU_ITEM_LINES);
        dlg.item_show[vis]=show;
        for (int k=0;k<show;++k) dlg.item_text[vis][k]=k<n?tmp[k]:(UiLine){0,0};
        ++vis;
    }
    if (dlg_trade_entry() && vis<DLG_MAX_TOPICS) {
        static const char trade_label[]="\xd2\xee\xf0\xe3\xee\xe2\xeb\xff: \xea\xf3\xef\xe8\xf2\xfc \xe8\xeb\xe8 \xef\xf0\xee\xe4\xe0\xf2\xfc";
        dlg.topic_map[vis]=-1;
        int plen=(int)sizeof(trade_label)-1;
        memcpy(dlg.item_prompt[vis],trade_label,(size_t)plen); dlg.item_prompt[vis][plen]=0;
        UiLine tmp[16];
        int n=ui_wrap(dlg.item_prompt[vis],plen,UI_MENU_W,tmp,16);
        int show=n<1?1:(n<DLG_MENU_ITEM_LINES?n:DLG_MENU_ITEM_LINES);
        dlg.item_show[vis]=show;
        for (int k=0;k<show;++k) dlg.item_text[vis][k]=k<n?tmp[k]:(UiLine){0,0};
        ++vis;
    }
    dlg.visible_count=vis;
    if (dlg.topic_sel>=vis) dlg.topic_sel=vis>0?vis-1:0;
    if (dlg.topic_sel<0) dlg.topic_sel=0;
    if (dlg.topic_scroll>dlg.topic_sel) dlg.topic_scroll=dlg.topic_sel;
    if (dlg.topic_scroll>=vis) dlg.topic_scroll=0;
}
static void dlg_menu_fix(void) {
    int count=dlg.visible_count;
    if (count<=0) { dlg.topic_sel=0; dlg.topic_scroll=0; return; }
    if (dlg.topic_sel<0) dlg.topic_sel=0;
    if (dlg.topic_sel>=count) dlg.topic_sel=count-1;
    if (dlg.topic_scroll>dlg.topic_sel) dlg.topic_scroll=dlg.topic_sel;
    for (;;) {
        int lines=0,end=dlg.topic_scroll;
        while (end<count && lines+dlg.item_show[end]<=DLG_MENU_LINES) { lines+=dlg.item_show[end]; end++; }
        if (dlg.topic_sel<end || dlg.topic_scroll>=count-1) break;
        dlg.topic_scroll++;
    }
}
static void dlg_enter_menu(void) {
    dlg.mode=DLG_MENU;
    dlg_menu_layout(); dlg_menu_fix();
    char msg[96];
    int total=(int)dlg_npcs[dlg.npc].topic_count+(dlg_trade_entry()?1:0);
    snprintf(msg,sizeof(msg),"Talk menu: %s %d/%d topics",npc_ascii_name(dlg.npc),
             dlg.visible_count,total);
    record(msg,false);
}
static void dlg_end(void) {
    if (dlg.mode!=DLG_NONE) {
        float p[3]={0,0,0},nyaw=0,nanim=0; bool nwalk=false; const char *nm=0;
        if (dlg.npc>=0 && dlg.npc<DLG_COUNT) npc_dlg_pos(dlg.npc,p,&nyaw,&nanim,&nwalk,&nm);
        float pm=sqrtf((player.pos[0]-dlg.start_px)*(player.pos[0]-dlg.start_px)+
                       (player.pos[1]-dlg.start_py)*(player.pos[1]-dlg.start_py)+
                       (player.pos[2]-dlg.start_pz)*(player.pos[2]-dlg.start_pz));
        float nmv=sqrtf((p[0]-dlg.start_nx)*(p[0]-dlg.start_nx)+(p[1]-dlg.start_ny)*(p[1]-dlg.start_ny)+
                        (p[2]-dlg.start_nz)*(p[2]-dlg.start_nz));
        if (dlg.npc>=0 && dlg.npc<DLG_MAX_NPCS) dlg_eval.talked[dlg.npc]=1;
        char msg[96];
        snprintf(msg,sizeof(msg),"Talk end: player moved %.2f, npc moved %.2f",pm,nmv);
        record(msg,false);
    }
    dlg.mode=DLG_NONE; dlg.npc=-1;
}
static bool dlg_begin(int npc,float *yaw,float *pitch) {
    if (!dlg_ok || npc<0 || npc>=DLG_COUNT || (u32)npc>=dlg_npc_count) return false;
#ifdef RW_CAPTURE
    debug_want_npc=-1;
#endif
    float p[3],nyaw,nanim; bool nwalk; const char *nm=0;
    if (!npc_dlg_pos(npc,p,&nyaw,&nanim,&nwalk,&nm)) return false;
    float dx=p[0]-player.pos[0],dy=p[1]-player.pos[1];
    float dist=sqrtf(dx*dx+dy*dy);
    *yaw=atan2f(dx,dy);
    float aim=(p[2]+95.f)-(player.pos[2]+112.f);
    *pitch=fminf(0.5f,fmaxf(-0.6f,atan2f(aim,dist>1.f?dist:1.f)));
    memset(&dlg,0,sizeof(dlg));
    dlg.npc=npc; dlg.greet=dlg_talk_count[npc]%dlg_npcs[npc].greet_count; dlg_talk_count[npc]++;
    dlg.start_px=player.pos[0]; dlg.start_py=player.pos[1]; dlg.start_pz=player.pos[2];
    dlg.start_nx=p[0]; dlg.start_ny=p[1]; dlg.start_nz=p[2];
    const RwDlgText *g=&dlg_greets[dlg_npcs[npc].first_greet+dlg.greet];
    dlg_load_text(g,UI_TEXT_W);
    dlg.mode=DLG_GREET;
    char msg[96];
    snprintf(msg,sizeof(msg),"Talk begin: %s greet %d/%u",nm,dlg.greet+1,(unsigned)dlg_npcs[npc].greet_count);
    record(msg,false);
    return true;
}
static void dlg_stage_hook(u32 info_id) {
    typedef struct { u32 info; const char *quest; int stage; } DlgHook;
    static const DlgHook hooks[]={
        {0x5c825,"FreeformRiverwood01",110}, // Faendal: A Lovely Letter (Faendal branch)
        {0x5c823,"FreeformRiverwood01",10},  // Sven: A Lovely Letter (Sven branch)
        {0xde1a0,"MQ102B",23},               // Ralof: joining the Stormcloaks
        {0x8afa2,"MS13",10},                 // Lucan: the Golden Claw
    };
    for (size_t i=0;i<sizeof(hooks)/sizeof(hooks[0]);++i) {
        if (hooks[i].info!=info_id) continue;
        u32 form=dlg_eval_quest_form_by_edid(&dlg_eval,hooks[i].quest);
        if (form && dlg_eval_set_stage(&dlg_eval,form,hooks[i].stage,1)) {
            char msg[96];
            snprintf(msg,sizeof(msg),"Quest stage: %s -> %d",hooks[i].quest,hooks[i].stage);
            record(msg,false);
        }
    }
}
static bool dlg_try_rent(const RwDlgText *r) {
    if (dlg.npc!=7 || r->info_id!=0x9cc9c || !journal_ok) return false;
    int res=jr_rent_room(&jr,&dlg_eval.gold,10);
    uint32_t id=res==1?RW_MISC_RENT_SUCCESS:(res==2?RW_MISC_RENT_ALREADY:RW_MISC_RENT_POOR);
    const RwMiscText *m=jr_misc(journal,id);
    char msg[96];
    if (res==1) snprintf(msg,sizeof(msg),"Rent room: paid 10 gold, gold now %d",dlg_eval.gold);
    else if (res==2) snprintf(msg,sizeof(msg),"Rent room: already rented, gold %d",dlg_eval.gold);
    else snprintf(msg,sizeof(msg),"Rent room: not enough gold (%d)",dlg_eval.gold);
    record(msg,false);
    if (m) dlg_load_chars(jr_text(journal)+m->text_off,m->text_len,UI_TEXT_W);
    else dlg_load_text(r,UI_TEXT_W);
    return true;
}
static void dlg_pick_topic(void) {
    const RwDlgNpc *np=&dlg_npcs[dlg.npc];
    if (dlg.topic_sel<0 || dlg.topic_sel>=dlg.visible_count) return;
    int ti=dlg.topic_map[dlg.topic_sel];
    if (ti==-1) { dlg_end(); trade_open_panel(); return; }
    if (ti<0 || ti>=np->topic_count) return;
    const RwDlgTopic *tp=&dlg_topics[np->first_topic+ti];
    u32 alt=tp->count>1?(u32)(dlg_talk_count[dlg.npc]%tp->count):0;
    const RwDlgText *r=&dlg_resps[tp->first+alt];
    bool rented=dlg_try_rent(r);
    if (!rented) dlg_load_text(r,UI_TEXT_W);
    dlg.mode=DLG_REPLY;
    char msg[128];
    snprintf(msg,sizeof(msg),"Talk topic: %s slot %d info %lx conds %u pages %d",npc_ascii_name(dlg.npc),
             dlg.topic_sel+1,(unsigned long)r->info_id,(unsigned)tp->cond_count,dlg.page_count);
    record(msg,false);
    dlg_stage_hook(r->info_id);
}
static void dlg_update(u32 down) {
    if (dlg.mode==DLG_NONE) return;
    switch (dlg.mode) {
    case DLG_GREET:
        if (down&KEY_A) {
            if (dlg.page+1<dlg.page_count) dlg.page++;
            else dlg_enter_menu();
        } else if ((down&KEY_DDOWN) && dlg.page+1<dlg.page_count) dlg.page++;
        else if ((down&KEY_DUP) && dlg.page>0) dlg.page--;
        else if ((down&KEY_B)||(down&KEY_SELECT)) dlg_end();
        break;
    case DLG_MENU: {
        int count=dlg.visible_count;
        if (down&KEY_DDOWN) { if (count>0) { dlg.topic_sel=(dlg.topic_sel+1)%count; dlg_menu_fix(); } }
        else if (down&KEY_DUP) { if (count>0) { dlg.topic_sel=(dlg.topic_sel+count-1)%count; dlg_menu_fix(); } }
        else if (down&KEY_A) dlg_pick_topic();
        else if ((down&KEY_B)||(down&KEY_SELECT)) dlg_end();
        break; }
    case DLG_REPLY:
        if (down&KEY_A) {
            if (dlg.page+1<dlg.page_count) dlg.page++;
            else dlg_enter_menu();
        } else if ((down&KEY_DDOWN) && dlg.page+1<dlg.page_count) dlg.page++;
        else if ((down&KEY_DUP) && dlg.page>0) dlg.page--;
        else if ((down&KEY_B)||(down&KEY_SELECT)) dlg_end();
        break;
    default: break;
    }
}

static void journal_prepare(void) {
    journal_line_count=0;
    if (!journal_ok || journal_count<=0) return;
    const RwJournalLog *lg=journal_entries[journal_sel].log;
    int n=lg->text_len; if (n>RW_DLG_MAX_RESPONSE) n=RW_DLG_MAX_RESPONSE;
    memcpy(journal_buf,jr_text(journal)+lg->text_off,(size_t)n);
    journal_buf[n]=0;
    int total=ui_wrap(journal_buf,n,UI_TEXT_W,journal_lines,24);
    journal_line_count=total<24?total:24;
}
static void journal_build_entries(void) {
    journal_count=0;
    if (!journal_ok) return;
    const RwJournalQuest *jq=jr_quests(journal);
    for (u32 i=0;i<journal->quest_count && i<RW_JOURNAL_MAX_QUESTS;++i) {
        int qi=dlg_eval_quest_index(&dlg_eval,jq[i].form_id);
        if (qi<0) continue;
        const DlgQuestState *qs=&dlg_eval.qstate[qi];
        if (!qs->running) continue;
        const RwJournalLog *lg=jr_latest_log(journal,&jq[i],qs);
        if (!lg) continue;
        journal_entries[journal_count].quest_row=(int)i;
        journal_entries[journal_count].log=lg;
        journal_count++;
    }
    if (journal_sel>=journal_count) journal_sel=journal_count>0?journal_count-1:0;
    if (journal_sel<0) journal_sel=0;
}
static void journal_open_panel(void) {
    if (!journal_ok) return;
    journal_open=true; journal_tab=0; journal_sel=0; inv_note[0]=0;
    journal_build_entries(); journal_prepare();
    char msg[96];
    snprintf(msg,sizeof(msg),"Journal open: %d active quests, gold %d, day %d %02d:00",
             journal_count,dlg_eval.gold,game_day,game_hour);
    record(msg,false);
}
static void inv_build(void) {
    inv_count=0;
    if (!journal_ok) return;
    for (u32 i=0;i<journal->item_count && i<RW_JOURNAL_MAX_ITEMS;++i)
        if (jr.inv[i]) inv_items[inv_count++]=(int)i;
    if (inv_sel>=inv_count) inv_sel=inv_count>0?inv_count-1:0;
    if (inv_sel<0) inv_sel=0;
    if (inv_sel<inv_scroll) inv_scroll=inv_sel;
    if (inv_sel>=inv_scroll+5) inv_scroll=inv_sel-4;
    if (inv_scroll>inv_count-1) inv_scroll=inv_count>0?inv_count-1:0;
    if (inv_scroll<0) inv_scroll=0;
}
static void inv_use_selected(void) {
    if (!journal_ok || inv_sel<0 || inv_sel>=inv_count) return;
    int idx=inv_items[inv_sel];
    int before=jr.inv[idx];
    int res=jr_use_item(journal,&jr,idx);
    const RwItemDef *it=&jr_items(journal)[idx];
    const char *txt=jr_text(journal);
    char name[96]; int nl=it->name_len<95?it->name_len:95;
    memcpy(name,txt+it->name_off,(size_t)nl); name[nl]=0;
    char lmsg[128]="Use item: none";
    switch (res) {
    case JR_USE_POTION:
        snprintf(inv_note,sizeof(inv_note),"\xc2\xfb\xef\xe8\xf2\xee: %s.",name);
        snprintf(lmsg,sizeof(lmsg),"Use item: %lx potion consumed, diseases cured",(unsigned long)it->form_id);
        break;
    case JR_USE_LEARNED:
        snprintf(inv_note,sizeof(inv_note),"\xc7\xe0\xea\xeb\xe8\xed\xe0\xed\xe8\xe5 \xe8\xe7\xf3\xf7\xe5\xed\xee.");
        snprintf(lmsg,sizeof(lmsg),"Use item: %lx spell tome learned (%d known)",(unsigned long)it->form_id,jr_learned_count(journal,&jr));
        break;
    case JR_USE_ALREADY_LEARNED:
        snprintf(inv_note,sizeof(inv_note),"\xd3\xe6\xe5 \xe8\xe7\xf3\xf7\xe5\xed\xee.");
        snprintf(lmsg,sizeof(lmsg),"Use item: %lx already learned",(unsigned long)it->form_id);
        break;
    case JR_USE_EQUIPPED:
        snprintf(inv_note,sizeof(inv_note),"\xcd\xe0\xe4\xe5\xf2\xee: %s.",name);
        snprintf(lmsg,sizeof(lmsg),"Use item: %lx equipped",(unsigned long)it->form_id);
        break;
    case JR_USE_UNEQUIPPED:
        snprintf(inv_note,sizeof(inv_note),"\xd1\xed\xff\xf2\xee: %s.",name);
        snprintf(lmsg,sizeof(lmsg),"Use item: %lx unequipped",(unsigned long)it->form_id);
        break;
    case JR_USE_UNUSABLE:
        snprintf(inv_note,sizeof(inv_note),"\xdd\xf2\xee\xf2 \xef\xf0\xe5\xe4\xec\xe5\xf2 \xef\xee\xea\xe0 \xed\xe5\xeb\xfc\xe7\xff \xe8\xf1\xef\xee\xeb\xfc\xe7\xee\xe2\xe0\xf2\xfc.");
        snprintf(lmsg,sizeof(lmsg),"Use item: %lx not usable yet",(unsigned long)it->form_id);
        break;
    default: break;
    }
    if (res!=JR_USE_NONE) {
        record(lmsg,false);
        if (res==JR_USE_POTION || res==JR_USE_LEARNED)
            record(before!=jr.inv[idx]?"Item consumed (inventory updated)":"Item unchanged",false);
        inv_build();
    }
}
static void journal_update(u32 down) {
    if (down&(KEY_B|KEY_L)) { journal_open=false; record("Journal close",false); return; }
    if (down&KEY_X) {
        journal_tab=!journal_tab; inv_note[0]=0;
        if (journal_tab) { inv_sel=0; inv_scroll=0; inv_build(); }
        char msg[64]; snprintf(msg,sizeof(msg),"Menu tab: %s",journal_tab?"inventory":"journal");
        record(msg,false);
        return;
    }
    if (journal_tab) {
        if (inv_count>0) {
            if (down&KEY_DDOWN) { inv_sel=(inv_sel+1)%inv_count; inv_build(); }
            else if (down&KEY_DUP) { inv_sel=(inv_sel+inv_count-1)%inv_count; inv_build(); }
            else if (down&KEY_A) inv_use_selected();
        }
    } else if (journal_count>0) {
        if (down&KEY_DDOWN) { journal_sel=(journal_sel+1)%journal_count; journal_prepare(); }
        else if (down&KEY_DUP) { journal_sel=(journal_sel+journal_count-1)%journal_count; journal_prepare(); }
    }
}
static int trade_row_h(int i) { return trade.show[i]*17+2; }
static void trade_fix(void) {
    int count=trade.count;
    if (count<=0) { trade.sel=0; trade.scroll=0; return; }
    if (trade.sel<0) trade.sel=0;
    if (trade.sel>=count) trade.sel=count-1;
    if (trade.scroll>trade.sel) trade.scroll=trade.sel;
    for (;;) {
        int h=0,end=trade.scroll;
        while (end<count && h+trade_row_h(end)<=TRADE_LIST_H) { h+=trade_row_h(end); end++; }
        if (trade.sel<end || trade.scroll>=count-1) break;
        trade.scroll++;
    }
}
static void trade_rebuild(void) {
    trade.count=0;
    if (!journal_ok) { trade.sel=trade.scroll=0; return; }
    const RwItemDef *items=jr_items(journal);
    const RwStock *stock=jr_stock(journal);
    if (trade.sell_mode) {
        for (u32 i=0;i<journal->item_count && trade.count<TRADE_MAX_ROWS;++i) {
            if (!jr.inv[i]) continue;
            int r=trade.count++;
            trade.item[r]=(int)i; trade.stock[r]=-1; trade.form[r]=items[i].form_id;
            trade.price[r]=jr_sell_price(items[i].value);
        }
    } else {
        for (u32 i=0;i<journal->stock_count && trade.count<TRADE_MAX_ROWS;++i) {
            if (jr.stock[i]==0) continue;
            int ii=jr_item_index(journal,stock[i].item_form);
            if (ii<0) continue;
            int r=trade.count++;
            trade.item[r]=ii; trade.stock[r]=(int)i; trade.form[r]=stock[i].item_form; trade.price[r]=(int)stock[i].price;
        }
    }
    const char *txt=jr_text(journal);
    for (int r=0;r<trade.count;++r) {
        const RwItemDef *it=&items[trade.item[r]];
        UiLine tmp[4];
        int n=ui_wrap(txt+it->name_off,it->name_len,TRADE_NAME_W,tmp,4);
        int show=n<1?1:(n<2?n:2);
        trade.show[r]=(u8)show;
        for (int k=0;k<show;++k) trade.lines[r][k]=k<n?tmp[k]:(UiLine){0,0};
    }
    trade_fix();
}
static void trade_open_panel(void) {
    if (!journal_ok) return;
    trade.open=true; trade.sell_mode=false; trade.npc=8; trade.sel=0; trade.scroll=0;
    trade_rebuild();
    char msg[96];
    snprintf(msg,sizeof(msg),"Trade open: Lucan stock %d gold %d",trade.count,dlg_eval.gold);
    record(msg,false);
}
static void trade_update(u32 down) {
    if (down&KEY_B) {
        char msg[96]; snprintf(msg,sizeof(msg),"Trade close: gold %d",dlg_eval.gold); record(msg,false);
        trade.open=false; return;
    }
    if (down&KEY_X) {
        trade.sell_mode=!trade.sell_mode; trade.sel=0; trade.scroll=0; trade_rebuild();
        char msg[64]; snprintf(msg,sizeof(msg),"Trade mode: %s (%d items)",trade.sell_mode?"sell":"buy",trade.count);
        record(msg,false); return;
    }
    if (trade.count>0) {
        if (down&KEY_DDOWN) { trade.sel=(trade.sel+1)%trade.count; trade_fix(); }
        else if (down&KEY_DUP) { trade.sel=(trade.sel+trade.count-1)%trade.count; trade_fix(); }
        else if (down&KEY_A) {
            int r=trade.sel; if (r<0 || r>=trade.count) return;
            uint32_t form=trade.form[r]; int before=dlg_eval.gold; bool ok;
            if (trade.sell_mode) ok=jr_sell(journal,&jr,&dlg_eval.gold,form);
            else ok=jr_buy(journal,&jr,&dlg_eval.gold,form);
            int delta=dlg_eval.gold-before;
            char msg[112];
            if (ok) snprintf(msg,sizeof(msg),"%s: %lx %+d gold, now %d",trade.sell_mode?"Trade sold":"Trade bought",(unsigned long)form,delta,dlg_eval.gold);
            else snprintf(msg,sizeof(msg),"%s failed: %lx (gold %d)",trade.sell_mode?"Trade sell":"Trade buy",(unsigned long)form,dlg_eval.gold);
            record(msg,false);
            trade_rebuild();
        }
    }
}
static bool near_bed(void) {
    if (!inside || !journal_ok || strcmp(current_room,"room02.bin")) return false;
    float dx=player.pos[0]-bed_pos[0],dy=player.pos[1]-bed_pos[1];
    return dx*dx+dy*dy<125.f*125.f && fabsf(player.pos[2]-bed_pos[2])<60.f;
}
static void sleep_prepare(void) {
    char txt[256];
    if (sleep_result)
        snprintf(txt,sizeof(txt),"\xc2\xfb \xf5\xee\xf0\xee\xf8\xee \xe2\xfb\xf1\xef\xe0\xeb\xe8\xf1\xfc. \xcd\xe0\xf1\xf2\xf3\xef\xe8\xeb \xe4\xe5\xed\xfc %d, 08:00.",sleep_day_num);
    else
        snprintf(txt,sizeof(txt),"\xd1\xed\xe0\xf7\xe0\xeb\xe0 \xf1\xed\xe8\xec\xe8\xf2\xe5 \xea\xee\xec\xed\xe0\xf2\xf3 \xf3 \xc4\xe5\xeb\xfc\xf4\xe8\xed\xfb.");
    memcpy(sleep_buf,txt,strlen(txt)+1);
    int tl=ui_wrap(sleep_buf,(int)strlen(sleep_buf),UI_TEXT_W,sleep_lines,8);
    sleep_line_count=tl<8?tl:8;
}
static void try_sleep(void) {
    if (!near_bed()) return;
    if (!jr.rented) {
        sleep_result=0; sleep_day_num=game_day;
        record("Sleep denied: room not rented",false);
    } else {
        jr.rented=0; game_day++; game_hour=8; sleep_result=1; sleep_day_num=game_day;
        char msg[96]; snprintf(msg,sizeof(msg),"Slept: day %d 08:00, rent consumed, rested",game_day);
        record(msg,false);
    }
    sleep_open=true;
    sleep_prepare();
}
static void sleep_update(u32 down) {
    if (down&(KEY_A|KEY_B|KEY_L)) { sleep_open=false; record("Sleep close",false); }
}
static void draw_sleep_build(void) {
    static const char title[]="\xd1\xee\xed";
    static const char ok_hint[]="A: \xcf\xf0\xee\xe4\xee\xeb\xe6\xe8\xf2\xfc";
    static const char no_hint[]="A: \xcf\xee\xed\xff\xf2\xed\xee";
    static const float gold[4]={1.f,0.86f,0.55f,1.f};
    static const float gray[4]={0.68f,0.72f,0.79f,1.f},body[4]={0.88f,0.87f,0.82f,1.f};
    ui_solid(0,0,UI_W,UI_H,0,0,0,0.50f);
    ui_solid(12,84,376,142,0.035f,0.05f,0.075f,0.94f);
    ui_solid(12,84,376,2,0.86f,0.69f,0.36f,1.f);
    ui_solid(12,224,376,2,0.86f,0.69f,0.36f,1.f);
    ui_solid(20,116,360,1,0.86f,0.69f,0.36f,0.40f);
    ui_text(20,92,title,sizeof(title)-1,gold);
    for (int k=0;k<sleep_line_count && k<4;++k) {
        const UiLine *ln=&sleep_lines[k];
        ui_text(20,128.f+(float)(k*17),sleep_buf+ln->off,ln->len,body);
    }
    const char *hint=sleep_result?ok_hint:no_hint;
    ui_text(20,198,hint,(int)(sleep_result?sizeof(ok_hint):sizeof(no_hint))-1,gray);
}
static void draw_journal_header(const char *title,int title_len) {
    static const char gold_label[]="\xc7\xee\xeb\xee\xf2\xee: ";
    static const float gold[4]={1.f,0.86f,0.55f,1.f},gray[4]={0.68f,0.72f,0.79f,1.f};
    char tbuf[48]; snprintf(tbuf,sizeof(tbuf),"\xc4\xe5\xed\xfc %d, %02d:00",game_day,game_hour);
    char gbuf[24]; snprintf(gbuf,sizeof(gbuf),"%d",dlg_eval.gold);
    int gl=(int)sizeof(gold_label)-1;
    int tw=ui_text_w(tbuf,(int)strlen(tbuf));
    int gw=ui_text_w(gold_label,gl)+ui_text_w(gbuf,(int)strlen(gbuf));
    int gx=380-gw, tx=gx-14-tw;
    ui_text(20,30,title,title_len,gold);
    ui_text((float)tx,30,tbuf,(int)strlen(tbuf),gray);
    ui_text((float)gx,30,gold_label,gl,gray);
    ui_text((float)(gx+ui_text_w(gold_label,gl)),30,gbuf,(int)strlen(gbuf),gold);
}
static void draw_journal_build(void) {
    static const char title_j[]="\xc6\xf3\xf0\xed\xe0\xeb";
    static const char title_i[]="\xc8\xed\xe2\xe5\xed\xf2\xe0\xf0\xfc";
    static const char empty[]="\xc0\xea\xf2\xe8\xe2\xed\xfb\xf5 \xe7\xe0\xe4\xe0\xed\xe8\xe9 \xed\xe5\xf2.";
    static const char empty_i[]="\xc8\xed\xe2\xe5\xed\xf2\xe0\xf0\xfc \xef\xf3\xf1\xf2.";
    static const char learned_lbl[]="\xc8\xe7\xf3\xf7\xe5\xed\xee: ";
    static const char hint_j[]="\xc2\xe2\xe5\xf0\xf5/\xc2\xed\xe8\xe7: \xe7\xe0\xe4\xe0\xed\xe8\xe5  X: \xe8\xed\xe2\xe5\xed\xf2\xe0\xf0\xfc  L/B: \xe7\xe0\xea\xf0\xfb\xf2\xfc";
    static const char hint_i[]="A: \xc8\xf1\xef\xee\xeb\xfc\xe7\xee\xe2\xe0\xf2\xfc  X: \xc6\xf3\xf0\xed\xe0\xeb  L/B: \xe7\xe0\xea\xf0\xfb\xf2\xfc";
    static const char equipped_tag[]="\x20\xed\xe0\xe4\xe5\xf2\xee";
    static const float gold[4]={1.f,0.86f,0.55f,1.f};
    static const float gray[4]={0.68f,0.72f,0.79f,1.f},body[4]={0.88f,0.87f,0.82f,1.f};
    ui_solid(0,0,UI_W,UI_H,0,0,0,0.40f);
    ui_solid(12,24,376,212,0.035f,0.05f,0.075f,0.93f);
    ui_solid(12,24,376,2,0.86f,0.69f,0.36f,1.f);
    ui_solid(12,234,376,2,0.86f,0.69f,0.36f,1.f);
    ui_solid(20,50,360,1,0.86f,0.69f,0.36f,0.40f);
    ui_solid(20,212,360,1,0.86f,0.69f,0.36f,0.40f);
    draw_journal_header(journal_tab?title_i:title_j,(int)(journal_tab?sizeof(title_i):sizeof(title_j))-1);
    if (journal_tab) {
        const RwItemDef *items=jr_items(journal);
        const char *txt=jr_text(journal);
        if (inv_count<=0) {
            ui_text(floorf((UI_W-ui_text_w(empty_i,sizeof(empty_i)-1))*.5f),120,empty_i,sizeof(empty_i)-1,gray);
        } else {
            float y=86.f; int shown=0;
            for (int r=inv_scroll;r<inv_count && shown<5;++r,++shown) {
                int idx=inv_items[r]; const RwItemDef *it=&items[idx];
                bool sel=r==inv_sel; const float *col=sel?gold:body;
                if (sel) ui_solid(20,y+4,4,8,1.f,0.86f,0.55f,1.f);
                ui_text(32,y,txt+it->name_off,it->name_len,col);
                char tag[32];
                if (jr.equipped[idx]) snprintf(tag,sizeof(tag),"%s",equipped_tag);
                else snprintf(tag,sizeof(tag),"x%d",jr.inv[idx]);
                int tw=ui_text_w(tag,(int)strlen(tag));
                ui_text(380.f-(float)tw,y,tag,(int)strlen(tag),jr.equipped[idx]?gold:gray);
                y+=17.f;
            }
        }
        if (jr_learned_count(journal,&jr)>0) {
            char lbuf[128]; int o=0;
            int ll=(int)sizeof(learned_lbl)-1;
            memcpy(lbuf,learned_lbl,(size_t)ll); o=ll;
            for (u32 i=0;i<journal->item_count && i<RW_JOURNAL_MAX_ITEMS && o<120;++i) {
                if (!jr.learned[i]) continue;
                if (o>ll && o<116) lbuf[o++]=',';
                if (o>ll && o<117) lbuf[o++]=' ';
                int n=items[i].name_len; if (n>126-o) n=126-o; if (n<0) n=0;
                memcpy(lbuf+o,txt+items[i].name_off,(size_t)n); o+=n;
            }
            lbuf[o]=0;
            ui_text(20,177,lbuf,o,body);
        }
        if (inv_note[0]) ui_text(20,196,inv_note,(int)strlen(inv_note),gold);
        ui_text(20,218,hint_i,(int)sizeof(hint_i)-1,gray);
        if (inv_count>0) {
            char ind[24]; snprintf(ind,sizeof(ind),"%d/%d",inv_sel+1,inv_count);
            ui_text(380.f-(float)ui_text_w(ind,(int)strlen(ind)),218,ind,(int)strlen(ind),gray);
        }
    } else {
        if (journal_count<=0) {
            ui_text(floorf((UI_W-ui_text_w(empty,sizeof(empty)-1))*.5f),118,empty,sizeof(empty)-1,gray);
        } else {
            const RwJournalQuest *jq=&jr_quests(journal)[journal_entries[journal_sel].quest_row];
            ui_text(20,58,jr_text(journal)+jq->name_off,jq->name_len,gold);
            ui_solid(20,80,360,1,0.86f,0.69f,0.36f,0.25f);
            for (int k=0;k<journal_line_count && k<7;++k) {
                const UiLine *ln=&journal_lines[k];
                ui_text(20,88.f+(float)(k*17),journal_buf+ln->off,ln->len,body);
            }
            char ind[24]; snprintf(ind,sizeof(ind),"%d/%d",journal_sel+1,journal_count);
            ui_text(380.f-(float)ui_text_w(ind,(int)strlen(ind)),218,ind,(int)strlen(ind),gray);
        }
        ui_text(20,218,hint_j,(int)sizeof(hint_j)-1,gray);
    }
}
static void draw_trade_build(void) {
    static const char suffix[]=" \x97 \xf2\xee\xf0\xe3\xee\xe2\xeb\xff";
    static const char gold_label[]="\xc7\xee\xeb\xee\xf2\xee: ";
    static const char buy_hint[]="A: \xca\xf3\xef\xe8\xf2\xfc   X: \xcf\xf0\xee\xe4\xe0\xf2\xfc   B: \xcd\xe0\xe7\xe0\xe4";
    static const char sell_hint[]="A: \xcf\xf0\xee\xe4\xe0\xf2\xfc   X: \xca\xf3\xef\xe8\xf2\xfc   B: \xcd\xe0\xe7\xe0\xe4";
    static const char no_items[]="\xcd\xe5\xf2 \xf2\xee\xe2\xe0\xf0\xee\xe2.";
    static const char no_sell[]="\xcd\xe5\xf2 \xef\xf0\xe5\xe4\xec\xe5\xf2\xee\xe2 \xe4\xeb\xff \xef\xf0\xee\xe4\xe0\xe6\xe8.";
    static const char zol[]=" \xe7\xee\xeb.";
    static const float gold[4]={1.f,0.86f,0.55f,1.f},gray[4]={0.68f,0.72f,0.79f,1.f},body[4]={0.88f,0.87f,0.82f,1.f};
    ui_solid(0,0,UI_W,UI_H,0,0,0,0.40f);
    ui_solid(12,52,376,184,0.035f,0.05f,0.075f,0.93f);
    ui_solid(12,52,376,2,0.86f,0.69f,0.36f,1.f);
    ui_solid(12,234,376,2,0.86f,0.69f,0.36f,1.f);
    ui_solid(20,77,360,1,0.86f,0.69f,0.36f,0.40f);
    ui_solid(20,211,360,1,0.86f,0.69f,0.36f,0.40f);
    const RwDlgNpc *np=&dlg_npcs[trade.npc];
    ui_text(20,57,dlg_text+np->name_off,np->name_len,gold);
    ui_text(20.f+(float)ui_text_w(dlg_text+np->name_off,np->name_len),57,suffix,sizeof(suffix)-1,gold);
    char gbuf[24]; snprintf(gbuf,sizeof(gbuf),"%d",dlg_eval.gold);
    int gl=(int)sizeof(gold_label)-1;
    int gx=380-ui_text_w(gold_label,gl)-ui_text_w(gbuf,(int)strlen(gbuf));
    ui_text((float)gx,57,gold_label,gl,gray);
    ui_text((float)(gx+ui_text_w(gold_label,gl)),57,gbuf,(int)strlen(gbuf),gold);
    if (trade.count<=0) {
        const char *msg=trade.sell_mode?no_sell:no_items;
        ui_text(floorf((UI_W-ui_text_w(msg,(int)strlen(msg)))*.5f),120,msg,(int)strlen(msg),gray);
    } else {
        const RwItemDef *items=jr_items(journal);
        const char *txt=jr_text(journal);
        float y=84.f; int idx=trade.scroll;
        for (; idx<trade.count; ++idx) {
            int h=trade_row_h(idx);
            if (y+(float)h>84+TRADE_LIST_H) break;
            bool sel=idx==trade.sel;
            const float *col=sel?gold:body;
            if (sel) ui_solid(20,y+4,4,8,1.f,0.86f,0.55f,1.f);
            const RwItemDef *it=&items[trade.item[idx]];
            for (int k=0;k<trade.show[idx] && k<2;++k) {
                const UiLine *ln=&trade.lines[idx][k];
                ui_text(32,y+(float)(k*17),txt+it->name_off+ln->off,ln->len,col);
            }
            char pbuf[24]; snprintf(pbuf,sizeof(pbuf),"%d",trade.price[idx]);
            int plen=(int)strlen(pbuf);
            int pw=ui_text_w(pbuf,plen)+ui_text_w(zol,(int)sizeof(zol)-1);
            float px=380.f-(float)pw;
            ui_text(px,y,pbuf,plen,sel?gold:gray);
            ui_text(px+(float)ui_text_w(pbuf,plen),y,zol,sizeof(zol)-1,sel?gold:gray);
            y+=(float)h;
        }
    }
    const char *fh=trade.sell_mode?sell_hint:buy_hint;
    ui_text(20,UI_FOOTER_Y,fh,(int)strlen(fh),gray);
    if (trade.count>0) {
        char ind[24]; snprintf(ind,sizeof(ind),"%d/%d",trade.sel+1,trade.count);
        ui_text(380.f-(float)ui_text_w(ind,(int)strlen(ind)),UI_FOOTER_Y,ind,(int)strlen(ind),gray);
    }
}
static void draw_ui(int talk_npc) {
    if (!font_ok) return;
    ui_glyphs=0; ui_solids=0;
    static const float white[4]={0.94f,0.93f,0.88f,1.f},gold[4]={1.f,0.86f,0.55f,1.f};
    static const float gray[4]={0.68f,0.72f,0.79f,1.f},body[4]={0.88f,0.87f,0.82f,1.f};
    if (sleep_open) {
        draw_sleep_build();
    } else if (trade.open) {
        draw_trade_build();
    } else if (journal_open) {
        draw_journal_build();
    } else if (dlg.mode==DLG_NONE) {
        if (talk_npc>=0 && (u32)talk_npc<dlg_npc_count) {
            static const char prefix[]="A: \xcf\xee\xe3\xee\xe2\xee\xf0\xe8\xf2\xfc \x97 ";
            const RwDlgNpc *np=&dlg_npcs[talk_npc];
            int plen=(int)sizeof(prefix)-1;
            int w=ui_text_w(prefix,plen)+ui_text_w(dlg_text+np->name_off,np->name_len);
            float x0=floorf((UI_W-w)*.5f)-12; if (x0<8) x0=8;
            ui_solid(x0,204,(float)w+24,28,0.035f,0.05f,0.075f,0.88f);
            ui_solid(x0,204,(float)w+24,1.5f,0.86f,0.69f,0.36f,1.f);
            ui_text(x0+12,210,prefix,plen,gold);
            ui_text(x0+12+ui_text_w(prefix,plen),210,dlg_text+np->name_off,np->name_len,white);
        } else if (ui_prompt_bed) {
            static const char bed_lbl[]="A: \xd1\xef\xe0\xf2\xfc";
            int plen=(int)sizeof(bed_lbl)-1;
            int w=ui_text_w(bed_lbl,plen);
            float x0=floorf((UI_W-w)*.5f)-12;
            ui_solid(x0,204,(float)w+24,28,0.035f,0.05f,0.075f,0.88f);
            ui_solid(x0,204,(float)w+24,1.5f,0.86f,0.69f,0.36f,1.f);
            ui_text(x0+12,210,bed_lbl,plen,gold);
        }
    } else if (dlg.npc>=0 && (u32)dlg.npc<dlg_npc_count) {
        static const char menu_hint[]="A: \xc2\xfb\xe1\xf0\xe0\xf2\xfc   B: \xc2\xfb\xe9\xf2\xe8";
        static const char greet_hint[]="A: \xcf\xf0\xee\xe4\xee\xeb\xe6\xe8\xf2\xfc   B: \xc2\xfb\xe9\xf2\xe8";
        static const char next_hint[]="A: \xc4\xe0\xeb\xe5\xe5";
        static const char back_hint[]="A: \xca \xf2\xe5\xec\xe0\xec";
        static const char leave_hint[]="   B: \xc2\xfb\xe9\xf2\xe8";
        const RwDlgNpc *np=&dlg_npcs[dlg.npc];
        ui_solid(0,0,UI_W,UI_H,0.f,0.f,0.f,0.40f);
        ui_solid(12,UI_PANEL_Y,376,236-UI_PANEL_Y,0.035f,0.05f,0.075f,0.93f);
        ui_solid(12,UI_PANEL_Y,376,2,0.86f,0.69f,0.36f,1.f);
        ui_solid(12,234,376,2,0.86f,0.69f,0.36f,1.f);
        ui_solid(20,77,360,1,0.86f,0.69f,0.36f,0.40f);
        ui_solid(20,211,360,1,0.86f,0.69f,0.36f,0.40f);
        ui_text(20,57,dlg_text+np->name_off,np->name_len,gold);
        {
            static const char gold_label[]="\xc7\xee\xeb\xee\xf2\xee: ";
            int gl=(int)sizeof(gold_label)-1;
            char gbuf[24]; snprintf(gbuf,sizeof(gbuf),"%d",dlg_eval.gold);
            int gx=380-ui_text_w(gold_label,gl)-ui_text_w(gbuf,(int)strlen(gbuf));
            ui_text((float)gx,57,gold_label,gl,gray);
            ui_text((float)(gx+ui_text_w(gold_label,gl)),57,gbuf,(int)strlen(gbuf),gold);
        }
        char ind[24]; ind[0]=0;
        if (dlg.mode==DLG_MENU) {
            int count=dlg.visible_count; float y=UI_TEXT_Y;
            for (int i=dlg.topic_scroll;i<count;++i) {
                int show=dlg.item_show[i];
                if (y+(float)(show*UI_LINE_STEP)>UI_TEXT_Y+DLG_MENU_LINES*UI_LINE_STEP) break;
                bool sel=i==dlg.topic_sel;
                const float *col=sel?gold:body;
                if (sel) ui_solid(20,y+4,4,8,1.f,0.86f,0.55f,1.f);
                for (int k=0;k<show;++k) {
                    const UiLine *ln=&dlg.item_text[i][k];
                    ui_text(UI_MENU_X,y+(float)(k*UI_LINE_STEP),dlg.item_prompt[i]+ln->off,ln->len,col);
                }
                y+=(float)(show*UI_LINE_STEP);
            }
            ui_text(20,UI_FOOTER_Y,menu_hint,(int)sizeof(menu_hint)-1,gray);
            if (count>0) snprintf(ind,sizeof(ind),"%d/%d",dlg.topic_sel+1,count);
            else snprintf(ind,sizeof(ind),"0/0");
        } else {
            int first=dlg.page*DLG_PAGE_LINES;
            for (int k=0;k<DLG_PAGE_LINES && first+k<dlg.line_count;++k) {
                const UiLine *ln=&dlg.lines[first+k];
                ui_text(UI_TEXT_X,UI_TEXT_Y+(float)(k*UI_LINE_STEP),dlg.buf+ln->off,ln->len,body);
            }
            if (dlg.mode==DLG_GREET && dlg.page+1>=dlg.page_count) {
                ui_text(20,UI_FOOTER_Y,greet_hint,(int)sizeof(greet_hint)-1,gray);
            } else {
                bool more=dlg.page+1<dlg.page_count;
                const char *hint=more?next_hint:back_hint;
                int hlen=more?(int)sizeof(next_hint)-1:(int)sizeof(back_hint)-1;
                ui_text(20,UI_FOOTER_Y,hint,hlen,gray);
                ui_text(20.f+(float)ui_text_w(hint,hlen),UI_FOOTER_Y,leave_hint,(int)sizeof(leave_hint)-1,gray);
            }
            if (dlg.page_count>1) snprintf(ind,sizeof(ind),"%d/%d",dlg.page+1,dlg.page_count);
        }
        if (ind[0]) ui_text(380.f-(float)ui_text_w(ind,(int)strlen(ind)),UI_FOOTER_Y,ind,(int)strlen(ind),gray);
    } else {
        return;
    }
    if (!ui_solids && !ui_glyphs) return;
    static C3D_Mtx ortho;
    Mtx_OrthoTilt(&ortho,0,UI_W,UI_H,0,-1,1,false); // top screen framebuffer is rotated 90 degrees
    C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    C3D_FogGasMode(GPU_NO_FOG,GPU_PLAIN_DENSITY,false);
    C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ZERO);
    C3D_AlphaTest(false,GPU_ALWAYS,0);
    if (ui_solids) {
        GSPGPU_FlushDataCache(ui_solid_v,ui_solids*6*sizeof(RwVertex));
        bind_program(&solid,&ortho);
        buffers(ui_solid_v,NULL);
        C3D_DrawArrays(GPU_TRIANGLES,0,(int)(ui_solids*6));
        ++calls; triangles+=(int)(ui_solids*2);
    }
    if (ui_glyphs) {
        GSPGPU_FlushDataCache(ui_text_v,ui_glyphs*4*sizeof(RwVertex));
        GSPGPU_FlushDataCache(ui_text_uv,ui_glyphs*4*2*sizeof(float));
        bind_program(&mapped,&ortho);
        C3D_TexBind(0,&font_tex);
        buffers(ui_text_v,ui_text_uv);
        C3D_DrawElements(GPU_TRIANGLES,(int)(ui_glyphs*6),C3D_UNSIGNED_SHORT,ui_indices);
        ++calls; triangles+=(int)(ui_glyphs*2);
    }
}

static float axis(int value) { return abs(value)<15 ? 0 : value/156.f; }
#ifdef RW_CAPTURE
static void capture(const char *name) {
    u8 *pixels=gfxGetFramebuffer(GFX_TOP,GFX_LEFT,NULL,NULL);
    GSPGPU_InvalidateDataCache(pixels,400*240*3);
    FILE *out=fopen(name,"wb");
    if (out) {
        u8 line[400*3];
        for (int y=239;y>=0;--y) {
            for (int x=0;x<400;++x) memcpy(line+x*3,pixels+(x*240+y)*3,3);
            fwrite(line,1,sizeof(line),out);
        }
        fclose(out);
    }
}
#endif
// Fixed 30 Hz cadence: target two VBlank periods per frame and sleep in
// nanoseconds (svcSleepThread takes ns, svcGetSystemTick returns 268 MHz ticks).
static void pace_30(void) {
    static u64 last=0,measured=0;
    if (!last) {
        gspWaitForVBlank();
        last=svcGetSystemTick();
        gspWaitForVBlank();
        u64 now=svcGetSystemTick();
        measured=now-last;
        if (!measured) measured=SYSCLOCK_ARM11/60;
        last=now;
        return;
    }
    s64 target=(s64)last+2*(s64)measured;
    s64 left=target-(s64)svcGetSystemTick();
    s64 margin=SYSCLOCK_ARM11/500; // 2 ms in ticks
    if (left>margin) {
        s64 ns=((left-margin)*1000000000LL)/(s64)SYSCLOCK_ARM11;
        if (ns>0) svcSleepThread(ns);
    } else if (left>0) {
        s64 ns=(left*1000000000LL)/(s64)SYSCLOCK_ARM11;
        if (ns>0) svcSleepThread(ns);
    }
    gspWaitForVBlank();
    last=svcGetSystemTick();
}
static volatile unsigned gpu_clear,gpu_draw,gpu_copy;
static void on_clear(void *arg) { (void)arg; ++gpu_clear; }
static void on_draw(void *arg) { (void)arg; ++gpu_draw; }
static void on_copy(void *arg) { (void)arg; ++gpu_copy; }
static const char *submitted="init";
static void acquire(void) {
    u64 start=svcGetSystemTick();
    bool warned=false;
    while (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) {
        if (!warned && svcGetSystemTick()-start>3ULL*SYSCLOCK_ARM11) {
            char msg[160];
            snprintf(msg,sizeof(msg),"GPU queue timeout after %s: PSC0=%u P3D=%u PPF=%u. START exits",
                     submitted,gpu_clear,gpu_draw,gpu_copy);
            status(msg);
            warned=true;
        }
        if (warned) {
            hidScanInput();
            // C3D_Fini waits indefinitely for the same stalled queue.
            if (hidKeysHeld()&KEY_START) svcExitProcess();
        }
        svcSleepThread(1000000);
    }
}
#ifdef RW_CAPTURE
static void debug_face_npc(int ni,C3D_FVec *eye,float *yaw,float *pitch,bool *flying) {
    if (ni<0 || ni>=NPC_COUNT) return;
    debug_want_npc=ni;
    if (inside) { unload_room(); inside=false; active_door=-1; }
    if (cur_region!=river_region) switch_region(river_region);
    NpcState *s=&npc_states[ni];
    if (s->z<-1e5f) { s->x=s->ax; s->y=s->ay; npc_ground(s); }
    float px=s->x, py=s->y; bool placed=false;
    for (int k=0;k<8 && !placed;++k) {
        float a=s->yaw + (k? ((k&1)?1.f:-1.f)*((float)((k+1)/2))*0.7f : 0.f);
        float cx=s->x+sinf(a)*86.f, cy=s->y+cosf(a)*86.f;
        if (rw_floor(floor_map,cx,cy)==RW_BLOCKED) continue;
        bool neardoor=false;
        for (u32 di=0;di<pack.doors;++di) {
            float dx=cx-pack.door[di].outside_door[0],dy=cy-pack.door[di].outside_door[1];
            if (dx*dx+dy*dy<130.f*130.f) { neardoor=true; break; }
        }
        if (neardoor) continue;
        px=cx; py=cy; placed=true;
    }
    int g=rw_floor(floor_map,px,py);
    float gz=g==RW_BLOCKED?s->z:(float)g;
    float feet[3]={px,py,gz+2.f};
    float fyaw=atan2f(s->x-px,s->y-py);
    osk_player_place(&player,feet,fyaw);
    float dz=(s->z+95.f)-(gz+112.f);
    *yaw=fyaw; *pitch=fminf(0.5f,fmaxf(-0.6f,atan2f(dz,86.f))); *flying=false;
    eye->x=px; eye->y=py; eye->z=gz+112.f;
}
static int debug_walk_frames=0;
static void debug_view_door(const char *name,C3D_FVec *eye,float *yaw,float *pitch,bool *flying) {
    int di=find_door_named(name,0);
    if (di<0) return;
    teleport_door(di,eye,yaw,pitch,flying);
    *yaw+=3.14159265f; *pitch=0.06f;
    player.view_yaw=*yaw;
}
static void debug_view_door_far(const char *name,float dist,C3D_FVec *eye,float *yaw,float *pitch,bool *flying) {
    int di=find_door_named(name,0);
    if (di<0) return;
    if (inside) exit_door(active_door);
    const RwDoor *d=&pack.door[di];
    float oy=d->outside_spawn[5], px=0, py=0; bool ok=false;
    for (int k=0;k<5 && !ok;++k,dist*=.78f) {
        float cx=d->outside_spawn[0]+sinf(oy)*dist, cy=d->outside_spawn[1]+cosf(oy)*dist;
        int g=rw_floor(floor_map,cx,cy);
        if (g!=RW_BLOCKED && rw_clear(floor_map,cx,cy,g)) { px=cx; py=cy; ok=true; }
    }
    if (!ok) { debug_view_door(name,eye,yaw,pitch,flying); return; }
    int g=rw_floor(floor_map,px,py);
    float feet[3]={px,py,(float)g+2.f};
    float fyaw=atan2f(d->outside_door[0]-px,d->outside_door[1]-py);
    osk_player_place(&player,feet,fyaw);
    *yaw=fyaw; *pitch=0.10f; *flying=false;
    *eye=FVec3_New(px,py,g+112.f);
    debug_want_npc=-1;
}
static void debug_look(float x,float y,float yw,float pt,C3D_FVec *eye,float *yaw,float *pitch,bool *flying) {
    int want=region_at(x,y);
    if (want<0) { record("debug_look outside regions",false); return; }
    if (inside) exit_door(active_door);
    if (want!=cur_region && !switch_region(want)) return;
    int g=rw_floor(floor_map,x,y);
    if (g==RW_BLOCKED || !rw_clear(floor_map,x,y,g)) {
        char msg[96]; snprintf(msg,sizeof(msg),"debug_look blocked at %.0f %.0f",x,y);
        record(msg,false); return;
    }
    float feet[3]={x,y,(float)g+2.f};
    osk_player_place(&player,feet,yw);
    *yaw=yw; *pitch=pt; *flying=false;
    *eye=FVec3_New(x,y,g+112.f);
    debug_want_npc=-1;
}
static void debug_enter_room(int door_idx,C3D_FVec *eye,float *yaw,float *pitch,bool *flying) {
    if (inside) exit_door(active_door);
    if (!enter_door(door_idx)) return;
    *flying=false; *yaw=pack.door[door_idx].inside_spawn[5]; *pitch=0.f;
    float pos[3]; osk_player_render_pos(&player,pos);
    eye->x=pos[0]; eye->y=pos[1]; eye->z=pos[2]+112.f;
}
static void debug_face_inpc(int di,C3D_FVec *eye,float *yaw,float *pitch,bool *flying) {
    if (di<NPC_COUNT || di>=DLG_COUNT) return;
    debug_want_npc=di;
    InpcState *s=&inpc_states[di-NPC_COUNT];
    if (!inside || strcmp(s->room,current_room)) return;
    float doorx=pack.door[active_door].inside_door[0],doory=pack.door[active_door].inside_door[1];
    float px=s->x,py=s->y; bool placed=false;
    for (int k=0;k<16 && !placed;++k) {
        float off=k?((k&1)?1.f:-1.f)*((float)((k+1)/2))*0.4f:0.f;
        float a=s->yaw+off;
        float cx=s->x+sinf(a)*84.f,cy=s->y+cosf(a)*84.f;
        if (!interior_floor_at(cx,cy,s->z)) continue;
        float ddx=cx-doorx,ddy=cy-doory;
        if (ddx*ddx+ddy*ddy<185.f*185.f) continue;
        px=cx; py=cy; placed=true;
    }
    float feet[3]={px,py,s->z+2.f};
    float fyaw=atan2f(s->x-px,s->y-py);
    osk_player_place(&player,feet,fyaw);
    float dz=(s->z+95.f)-(s->z+112.f);
    *yaw=fyaw; *pitch=fminf(0.5f,fmaxf(-0.6f,atan2f(dz,84.f))); *flying=false;
    eye->x=px; eye->y=py; eye->z=s->z+112.f;
}
static void debug_face_bed(C3D_FVec *eye,float *yaw,float *pitch,bool *flying) {
    if (!inside || strcmp(current_room,"room02.bin")) return;
    static const float opts[5][2]={{-786,-830},{-800,-820},{-800,-840},{-780,-860},{-780,-880}};
    float px=opts[0][0],py=opts[0][1]; bool found=false;
    for (int i=0;i<5&&!found;++i)
        if (interior_floor_at(opts[i][0],opts[i][1],0.f)) { px=opts[i][0]; py=opts[i][1]; found=true; }
    float feet[3]={px,py,2.f};
    float fyaw=atan2f(bed_pos[0]-px,bed_pos[1]-py);
    osk_player_place(&player,feet,fyaw);
    float dist=sqrtf((bed_pos[0]-px)*(bed_pos[0]-px)+(bed_pos[1]-py)*(bed_pos[1]-py));
    float aim=(bed_pos[2]+40.f)-(bed_pos[2]+112.f);
    *yaw=fyaw; *pitch=fminf(0.5f,fmaxf(-0.6f,atan2f(aim,dist>1.f?dist:1.f))); *flying=false;
    eye->x=px; eye->y=py; eye->z=112.f;
    debug_want_npc=-1;
}
#endif

static void city_sample(unsigned frame,u64 tick) {
    static unsigned times[60],count,view;
    static u64 prev;
    static float gpu,peak;
    static bool room;
    if (frame<167 || view!=city_view || room!=inside || (!inside && resident<RW_SLOTS)) {
        count=0; prev=0; gpu=peak=0; view=city_view; room=inside;
        return;
    }
    if (prev) {
        unsigned us=(unsigned)((tick-prev)*1000000ULL/SYSCLOCK_ARM11);
        unsigned j=count++;
        while (j && times[j-1]>us) { times[j]=times[j-1]; --j; }
        times[j]=us;
        float ms=C3D_GetDrawingTime();
        gpu+=ms; peak=fmaxf(peak,ms);
    }
    prev=tick;
    if (count==60) {
        unsigned sum=0;
        for (unsigned j=0;j<count;++j) sum+=times[j];
        char msg[168];
        snprintf(msg,sizeof(msg),"Solitude view %u interior %d: 60 frames %.2f fps p95 %.2f ms max %.2f ms GPU avg %.2f peak %.2f grounded %d",
                 view,room,60000000.f/sum,times[56]*.001f,times[59]*.001f,gpu/60,peak,player.grounded);
        snprintf(msg+strlen(msg),sizeof(msg)-strlen(msg)," detail %u",city_detail);
        record(msg,false);
        count=0; prev=0; gpu=peak=0;
    }
}
static void run(void) {
    C3D_FVec eye=FVec3_New(0,0,0);
    bool flying=false,reset=true;
    float yaw=0,pitch=0;
    u64 start=osGetTime(),last=start,sample=start;
    unsigned frame=0,frames=0;
    float worst=0,io_max=0;
    consoleClear();
    printf("%s / New 3DS   Test 37\nVideo: %s\nCircle: move  Stick: look  START: exit\nA door/talk/bed  R jump  X sprint  B fly\nL+SELECT inn  R+SELECT next door\nSELECT %s  Y maps  ZL fog  ZR waves\n",
           solitude?"Solitude":"Whiterun Valley",basic_video?"basic":fx_video?"full horizon":"sky + water",
           solitude?"view":"bridge");
    int door_cursor=find_inn_door();
    char prompt[48]="";
    bool l_prev=false; int l_hold=0; bool l_combo=false;
    while (aptMainLoop()) {
        pace_30();
        const u64 frame_tick=svcGetSystemTick();
        hidScanInput();
        u32 down=hidKeysDown(),held=hidKeysHeld();
        if (pe_pause) --pe_pause;
        if (pe_faces && C3D_GetDrawingTime()>28.f) pe_pause=90;
        if ((down&KEY_TOUCH) && pe_ready) {
            pe_mode=(pe_mode+1)%3; pe_pause=0;
            record(pe_mode==1?"PE Catmull-Clark":pe_mode==2?"PE Loop":"PE off",false);
        }
#ifdef RW_CAPTURE
        if (solitude) {
            if (frame>=231 && frame<240) {
                pitch=-.88f;
                yaw=1.14f+((int)frame-235)*.04f;
            }
            if (frame==240 || frame==480) down|=KEY_SELECT;
            if (frame==720) debug_enter_room(find_inn_door(),&eye,&yaw,&pitch,&flying);
            if (frame==840) break;
        } else {
#ifdef RW_PE_TEST
        if (frame==135) frame=6000;
        if (frame>=6000 && frame<6540) {
            int i=(frame-6000)/60,step=(frame-6000)%60;
            NpcState *s=npc_states+(i<3?0:4);
            pe_mode=i%3; pe_pause=0;
            if (!step && !pe_mode) {
                s->walking=false; s->wait=20;
                float a=s->yaw+(i>=6?1.32f:0),dist=i>=6?24:34;
                yaw=a+M_PI; pitch=0; flying=true;
                eye=FVec3_New(s->x+sinf(a)*dist,s->y+cosf(a)*dist,s->z+121);
            }
            s->anim_t=1.f;
            static float gpu,cpu,peak;
            static u64 tick;
            if (step==9) { tick=frame_tick; gpu=cpu=peak=0; }
            if (step>=10 && step<=54) {
                float g=C3D_GetDrawingTime();
                gpu+=g; cpu+=C3D_GetProcessingTime(); peak=fmaxf(g,peak);
            }
            if (step==54) {
                char text[160];
                snprintf(text,sizeof(text),"PE32 pose %d mode %d input %d GPU %.3f peak %.3f CPU %.3f frame %.3f",
                    i/3,pe_mode,pe_faces,gpu/45,peak,cpu/45,(frame_tick-tick)*(1000.f/SYSCLOCK_ARM11)/45);
                record(text,false);
                snprintf(text,sizeof(text),"sdmc:/pe32-%d.bgr",i);
                capture(text);
            }
        }
        if (frame==6540) break;
#endif
#ifdef RW_PORTRAITS
        if (frame==135) frame=5000;
        if (frame>=5000 && frame<5540) {
            static const int order[]={0,4,1,2,3,5,6,7,8};
            int ni=order[(frame-5000)/60],step=(frame-5000)%60;
            if (!step && ni<NPC_COUNT) {
                NpcState *s=npc_states+ni;
                s->walking=false; s->wait=6;
                debug_face_npc(ni,&eye,&yaw,&pitch,&flying);
                s->yaw=yaw+M_PI;
            } else if (!step) {
                if (ni==6 || ni==8) {
                    if (inside) exit_door(active_door);
                    debug_enter_room(find_door_named(ni==6?"Sleeping Giant Inn":"Riverwood Trader",0),
                                     &eye,&yaw,&pitch,&flying);
                }
                debug_face_inpc(ni,&eye,&yaw,&pitch,&flying);
                inpc_states[ni-NPC_COUNT].yaw=yaw+M_PI;
            }
            if (step==26 || step==54) {
                char path[80];
                snprintf(path,sizeof(path),"sdmc:/portrait-%d-%d.bgr",ni,step);
                capture(path);
            }
            if (step==28) {
                float pos[3],angle,anim; bool moving; const char *name;
                if (!npc_dlg_pos(ni,pos,&angle,&anim,&moving,&name)) break;
                flying=true;
                eye=FVec3_New(pos[0]+sinf(angle)*42,pos[1]+cosf(angle)*42,pos[2]+113);
                pitch=0;
            }
        }
        if (frame==5540) break;
#endif
#ifdef RW_BORDER_TEST
        if (frame==660) frame=3680;
#endif
        // Measure complete paced frames, excluding screenshot writes and
        // debug teleports. Gather without writing to SD during the walk.
        static u64 prev_tick;
        static unsigned samples[126];
        const unsigned walks[]={3752,4070,4240,4390};
        for (unsigned w=0;w<4;++w) {
            unsigned elapsed=frame-walks[w];
            if (!elapsed || elapsed>126) continue;
            unsigned us=(unsigned)((frame_tick-prev_tick)*1000000ULL/SYSCLOCK_ARM11);
            unsigned i=elapsed-1;
            while (i && samples[i-1]>us) { samples[i]=samples[i-1]; --i; }
            samples[i]=us;
            if (elapsed==126) {
                unsigned slow=0;
                for (i=0;i<126;++i) slow+=samples[i]>40000;
                char msg[152];
                snprintf(msg,sizeof(msg),"Walk %u: region %d grounded %d, 126 frames us p50 %u p95 %u max %u over40ms %u",
                         w,cur_region,player.grounded,samples[62],samples[119],samples[125],slow);
                record(msg,false);
            }
        }
        prev_tick=frame_tick;
        // Journal at the very start: one active quest (Before the Storm), 100 gold.
        if (frame>=12 && frame<15) held|=KEY_L;
        if (frame==28) capture("sdmc:/rw16-journal-start.bgr");
        if (frame==36) down|=KEY_B;
#ifdef RW_BORDER_TEST
        if (frame==181) down|=KEY_SELECT;
#else
        if (frame==140) down|=KEY_SELECT;
#endif
        if (frame==270) down|=KEY_A;
        if (frame==405) { held|=KEY_L; down|=KEY_SELECT; }
        if (frame==465) down|=KEY_A;
        if (frame>=595 && frame<650) held|=KEY_DUP;
        if (frame==655) capture("sdmc:/rw-roof.bgr");
        if (frame==665) down|=KEY_A;
        if (frame==700) teleport_door(find_door_named("Gerdur's House",0),&eye,&yaw,&pitch,&flying);
        if (frame==800) teleport_door(find_door_named("Alvor's House",0),&eye,&yaw,&pitch,&flying);
        if (frame==900) teleport_door(find_door_named("Riverwood Trader",1),&eye,&yaw,&pitch,&flying);
        if (frame==1000) teleport_door(find_door_named("Faendal's House",0),&eye,&yaw,&pitch,&flying);
        if (frame==1100) teleport_door(find_door_named("Riverwood Trader",0),&eye,&yaw,&pitch,&flying);
        if (frame==1200) teleport_door(find_door_named("Sven's House",0),&eye,&yaw,&pitch,&flying);
        if (frame==720 || frame==820 || frame==920 || frame==1020 || frame==1120 || frame==1220) down|=KEY_A;
        if (frame==760) capture("sdmc:/rw-gerdur.bgr");
        if (frame==860) capture("sdmc:/rw-alvor.bgr");
        if (frame==960) capture("sdmc:/rw-trader-up.bgr");
        if (frame==1060) capture("sdmc:/rw-faendal.bgr");
        if (frame==1160) capture("sdmc:/rw-trader.bgr");
        if (frame==1260) capture("sdmc:/rw-sven.bgr");
        if (frame==780 || frame==880 || frame==980 || frame==1080 || frame==1180 || frame==1280) down|=KEY_A;
        // Dialogue capture: street -> face Alvor -> greet -> menu -> topic -> pages -> exit.
        if (frame==1300) reset=true;
        if (frame==1345) debug_face_npc(0,&eye,&yaw,&pitch,&flying);
        if (frame==1350) capture("sdmc:/rw-talk-prompt.bgr");
        if (frame==1360) down|=KEY_A;
        if (frame==1370) { held|=KEY_DRIGHT; down|=KEY_R; } // must be ignored while talking
        if (frame==1380) capture("sdmc:/rw-dlg-greet.bgr");
        if (frame==1390) down|=KEY_A;
        if (frame==1410) capture("sdmc:/rw-dlg-menu.bgr");
        if (frame==1420) down|=KEY_DDOWN;
        if (frame==1425) held|=KEY_DUP; // must be ignored while talking
        if (frame==1430) down|=KEY_A;
        if (frame==1450) capture("sdmc:/rw-dlg-reply.bgr");
        if (frame==1460) down|=KEY_A;
        if (frame==1480) capture("sdmc:/rw-dlg-reply2.bgr");
        if (frame==1490) down|=KEY_A;
        if (frame==1500) down|=KEY_B;
        if (frame==1520) capture("sdmc:/rw-after-dlg.bgr");
        if (frame==1536) debug_face_npc(5,&eye,&yaw,&pitch,&flying);
        if (frame==1540) capture("sdmc:/rw-gerdur-prompt.bgr");
        if (frame==1545) down|=KEY_A;
        if (frame==1555) down|=KEY_A;
        if (frame==1565) down|=KEY_DDOWN;
        if (frame==1575) down|=KEY_DDOWN;
        if (frame==1580) capture("sdmc:/rw-gerdur-menu.bgr");
        if (frame==1585) down|=KEY_A;
        if (frame==1605) capture("sdmc:/rw-gerdur-reply.bgr");
        if (frame==1615) down|=KEY_B;
        // Interior residents: Sleeping Giant Inn (Orgnar, Delphine) and Riverwood Trader (Lucan).
        if (frame==1630) debug_enter_room(find_door_named("Sleeping Giant Inn",0),&eye,&yaw,&pitch,&flying);
        if (frame==1645) debug_face_inpc(6,&eye,&yaw,&pitch,&flying);
        if (frame==1656) capture("sdmc:/rw15-orgnar-prompt.bgr");
        if (frame==1660) down|=KEY_A;
        if (frame==1680) capture("sdmc:/rw15-orgnar-greet.bgr");
        if (frame==1690) down|=KEY_A;
        if (frame==1710) capture("sdmc:/rw15-orgnar-menu.bgr");
        if (frame==1720) down|=KEY_A;
        if (frame==1740) capture("sdmc:/rw15-orgnar-reply.bgr");
        if (frame==1750) down|=KEY_A;
        if (frame==1760) down|=KEY_B;
        if (frame==1770) debug_face_inpc(7,&eye,&yaw,&pitch,&flying);
        if (frame==1782) capture("sdmc:/rw15-delphine-prompt.bgr");
        if (frame==1790) down|=KEY_A;
        if (frame==1810) capture("sdmc:/rw15-delphine-greet.bgr");
        if (frame==1820) down|=KEY_A;
        if (frame==1840) capture("sdmc:/rw15-delphine-menu.bgr");
        if (frame==1860) down|=KEY_A; // slot 0: rent room for 10 gold
        if (frame==1880) capture("sdmc:/rw16-delphine-rent.bgr");
        if (frame==1890) down|=KEY_A;
        if (frame==1900) down|=KEY_B;
        if (frame==1910) debug_enter_room(find_door_named("Riverwood Trader",0),&eye,&yaw,&pitch,&flying);
        if (frame==1925) debug_face_inpc(8,&eye,&yaw,&pitch,&flying);
        if (frame==1938) capture("sdmc:/rw15-lucan-prompt.bgr");
        if (frame==1950) down|=KEY_A;
        if (frame==1970) capture("sdmc:/rw15-lucan-greet.bgr");
        if (frame==1980) down|=KEY_A;
        if (frame==2000) capture("sdmc:/rw15-lucan-menu.bgr");
        if (frame==2005 || frame==2015) down|=KEY_DDOWN; // select trade entry (slot 3)
        if (frame==2025) down|=KEY_A;                   // open trade overlay (gold 290)
        if (frame==2040) capture("sdmc:/rw17-trade-buy.bgr");
        if (frame==2050) down|=KEY_A;                   // buy CureDisease (79) -> 211
        if (frame==2070) capture("sdmc:/rw17-trade-cured.bgr");
        if (frame==2080) down|=KEY_X;                   // sell mode (CureDisease 26)
        if (frame==2100) capture("sdmc:/rw17-trade-sell.bgr");
        if (frame==2110) down|=KEY_A;                   // sell -> 237, sell list empty
        if (frame==2130) capture("sdmc:/rw17-trade-sold.bgr");
        if (frame==2140) down|=KEY_X;                   // buy mode again
        if (frame==2150) down|=KEY_A;                   // buy CureDisease -> 158
        if (frame==2160) capture("sdmc:/rw17-trade-rebuy.bgr");
        if (frame==2170) down|=KEY_A;                   // buy Clairvoyance tome (50) -> 108
        if (frame==2180 || frame==2190 || frame==2200 || frame==2210 || frame==2220) down|=KEY_DDOWN;
        if (frame==2230) down|=KEY_A;                   // buy Blue Mage Robes (5) -> 103
        if (frame==2250) capture("sdmc:/rw17-trade-robes.bgr");
        if (frame==2260) down|=KEY_B;                   // close trade
        if (frame==2270) down|=KEY_A;                   // talk to Lucan again
        if (frame==2290) down|=KEY_A;                   // greet -> menu
        if (frame==2300) down|=KEY_DDOWN;               // slot 1: Golden Claw offer
        if (frame==2310) down|=KEY_A;
        if (frame==2330) capture("sdmc:/rw17-lucan-ms13.bgr");
        if (frame==2340) down|=KEY_B;
        // Quest gating: Ralof's join-Stormcloaks topic disappears after MQ102B advances.
        if (frame==2350) debug_face_npc(1,&eye,&yaw,&pitch,&flying);
        if (frame==2362) capture("sdmc:/rw15-ralof-prompt.bgr");
        if (frame==2370) down|=KEY_A;
        if (frame==2390) down|=KEY_A;
        if (frame==2410) capture("sdmc:/rw15-ralof-menu-before.bgr");
        if (frame==2420 || frame==2432 || frame==2444 || frame==2456) down|=KEY_DDOWN;
        if (frame==2468) capture("sdmc:/rw15-ralof-join-selected.bgr");
        if (frame==2476) down|=KEY_A;
        if (frame==2498) capture("sdmc:/rw15-ralof-reply.bgr");
        if (frame==2508) down|=KEY_A;
        if (frame==2530) capture("sdmc:/rw15-ralof-menu-after.bgr");
        if (frame==2540) down|=KEY_B;
        // Journal (2 quests), then inventory tab: drink potion, learn spell, equip robes.
        if (frame>=2546 && frame<2549) held|=KEY_L;
        if (frame==2562) capture("sdmc:/rw17-journal-2quests.bgr");
        if (frame==2572) down|=KEY_DDOWN;
        if (frame==2586) capture("sdmc:/rw17-journal-ms13.bgr");
        if (frame==2596) down|=KEY_X;                   // inventory tab
        if (frame==2610) capture("sdmc:/rw17-inventory.bgr");
        if (frame==2620) down|=KEY_A;                   // drink CureDisease
        if (frame==2640) capture("sdmc:/rw17-inventory-potion.bgr");
        if (frame==2650) down|=KEY_A;                   // read Clairvoyance tome
        if (frame==2670) capture("sdmc:/rw17-inventory-learned.bgr");
        if (frame==2680) down|=KEY_A;                   // equip mage robes
        if (frame==2700) capture("sdmc:/rw17-inventory-equipped.bgr");
        if (frame==2710) down|=KEY_A;                   // unequip robes
        if (frame==2730) capture("sdmc:/rw17-inventory-unequipped.bgr");
        if (frame==2740) down|=KEY_B;                   // close journal
        // Sven: start A Lovely Letter (stage 10), then open the 3-quest journal.
        if (frame==2750) debug_face_npc(2,&eye,&yaw,&pitch,&flying);
        if (frame==2762) capture("sdmc:/rw16-sven-prompt.bgr");
        if (frame==2770) down|=KEY_A;
        if (frame==2790) down|=KEY_A;
        if (frame==2810) capture("sdmc:/rw16-sven-menu.bgr");
        if (frame==2820 || frame==2832) down|=KEY_DDOWN; // slot 2: Freeform intro
        if (frame==2842) down|=KEY_A;
        if (frame==2862) capture("sdmc:/rw16-sven-freeform.bgr");
        if (frame==2872) down|=KEY_B;
        if (frame>=2880 && frame<2883) held|=KEY_L;
        if (frame==2896) capture("sdmc:/rw17-journal-3quests.bgr");
        if (frame==2906) down|=KEY_DDOWN;
        if (frame==2920) capture("sdmc:/rw17-journal-freeform.bgr");
        if (frame==2930) down|=KEY_DDOWN;
        if (frame==2944) capture("sdmc:/rw17-journal-ms13b.bgr");
        if (frame==2954) down|=KEY_B;
        // Rented room bed: sleep once (success), then again without rent (denied).
        if (frame==2962) debug_enter_room(find_door_named("Sleeping Giant Inn",0),&eye,&yaw,&pitch,&flying);
        if (frame==2974) debug_face_bed(&eye,&yaw,&pitch,&flying);
        if (frame==2986) capture("sdmc:/rw17-bed-prompt.bgr");
        if (frame==2996) down|=KEY_A;
        if (frame==3016) capture("sdmc:/rw17-sleep.bgr");
        if (frame==3026) down|=KEY_A;
        if (frame==3036) down|=KEY_A;
        if (frame==3056) capture("sdmc:/rw17-sleep-denied.bgr");
        if (frame==3066) down|=KEY_A;
        // Test 18: the expanded Whiterun Valley grid. View the three new
        // buildings from the field, enter them (Pelagia Farm, Honningbrew
        // Meadery hall + cellar), plus two Whiterun-valley viewpoints. Each
        // teleport leaves enough frames for the six detail slots to stream.
        if (frame==3072) debug_view_door_far("PelagiaFarm",420.f,&eye,&yaw,&pitch,&flying);
        if (frame==3134) capture("sdmc:/rw18-pelagia-out.bgr");
        if (frame==3140) debug_view_door("PelagiaFarm",&eye,&yaw,&pitch,&flying);
        if (frame==3152) down|=KEY_A;                   // enter PelagiaFarm (room08)
        if (frame==3188) capture("sdmc:/rw18-pelagia-in.bgr");
        if (frame==3200) down|=KEY_A;                   // exit to outside spawn
        if (frame==3220) debug_view_door_far("HonningbrewMeadery01",420.f,&eye,&yaw,&pitch,&flying);
        if (frame==3282) capture("sdmc:/rw18-honningbrew-out.bgr");
        if (frame==3288) debug_enter_room(find_door_named("HonningbrewMeadery01",0),&eye,&yaw,&pitch,&flying); // room07 (spawn is 211 units from its door)
        if (frame==3330) capture("sdmc:/rw18-honningbrew-in.bgr");
        if (frame==3342) down|=KEY_A;                   // exit
        if (frame==3362) debug_view_door_far("HonningbrewMeadery03",420.f,&eye,&yaw,&pitch,&flying);
        if (frame==3424) capture("sdmc:/rw18-meadery03-out.bgr");
        if (frame==3430) debug_view_door("HonningbrewMeadery03",&eye,&yaw,&pitch,&flying);
        if (frame==3442) down|=KEY_A;                   // enter room06
        if (frame==3474) capture("sdmc:/rw18-meadery03-in.bgr");
        if (frame==3486) down|=KEY_A;                   // exit
        if (frame==3506) debug_look(34816.f,-18500.f,1.35f,0.06f,&eye,&yaw,&pitch,&flying);
        if (frame==3570) capture("sdmc:/rw18-whiterun-view.bgr");
        if (frame==3582) debug_look(33300.f,-16200.f,0.6f,0.06f,&eye,&yaw,&pitch,&flying);
        if (frame==3646) capture("sdmc:/rw18-whiterun-view2.bgr");
        // Test 19: region streaming. Return to Riverwood (region 0), place the
        // player on the road just south of the region 0/2 border (y=-36864)
        // and walk north with synthetic circle input; the main loop must detect
        // the crossing, stream region 2 in and keep the player on the road.
        if (frame==3680) debug_look(24500.f,-37150.f,0.0f,0.04f,&eye,&yaw,&pitch,&flying);
        if (frame==3740) capture("sdmc:/rw19-road-r0.bgr");
        if (frame==3752) debug_walk_frames=110;
        if (frame==3880) capture("sdmc:/rw19-road-r2.bgr");
        if (frame==3892) debug_look(24500.f,-36150.f,3.14159265f,0.03f,&eye,&yaw,&pitch,&flying);
        if (frame==3952) capture("sdmc:/rw19-r2-south.bgr");
        if (frame==3966) { flying=true; eye=FVec3_New(24500,-36150,2100); yaw=3.14f; pitch=-.24f; }
        if (frame==4010) capture("sdmc:/rw26-valley-a.bgr");
        if (frame==4012) eye.x+=1800;
        if (frame==4056) capture("sdmc:/rw26-valley-b.bgr");
        if (frame==4060) debug_look(24500.f,-36150.f,3.14159265f,0.03f,&eye,&yaw,&pitch,&flying);
        if (frame==4070) debug_walk_frames=110;
        if (frame==4220) {
            char msg[128];
            snprintf(msg,sizeof(msg),"Return walk: region %d, eye %.0f %.0f %.0f, grounded %d",
                     cur_region,eye.x,eye.y,eye.z,player.grounded);
            record(msg,false);
            capture("sdmc:/rw28-return.bgr");
        }
        if (frame==4230) debug_look(24500.f,-37150.f,0.f,.04f,&eye,&yaw,&pitch,&flying);
        if (frame==4380) debug_look(24500.f,-36150.f,3.14159265f,.03f,&eye,&yaw,&pitch,&flying);
        if (frame==4240 || frame==4390) debug_walk_frames=110;
        if (frame==4520) debug_enter_room(find_inn_door(),&eye,&yaw,&pitch,&flying);
        if (frame==4570) capture("sdmc:/rw28-after-cache.bgr");
        if (frame==4574) break;
        }
#endif
        if (down&KEY_START) break;
        u64 now=osGetTime();
        float dt=fminf(.1f,(now-last)*.001f);
        bool was_talking=dlg.mode!=DLG_NONE;
        bool was_modal=was_talking || journal_open || trade.open || sleep_open;
        if (!was_modal) worst=fmaxf(worst,now-last);
        last=now;
        if (was_talking) {
            dlg_update(down);
        } else if (sleep_open) {
            sleep_update(down);
        } else if (journal_open) {
            journal_update(down);
        } else if (trade.open) {
            trade_update(down);
        } else {
            // L tap (release without SELECT) opens the journal; L+SELECT stays a door shortcut.
            bool l_held=(held&KEY_L)!=0;
            if (l_held) {
                if (down&KEY_L) { l_hold=0; l_combo=false; }
                l_hold++;
                if ((held|down)&KEY_SELECT) l_combo=true;
            } else if (l_prev) {
                if (!l_combo && l_hold>0 && l_hold<25) journal_open_panel();
                l_hold=0; l_combo=false;
            }
            l_prev=l_held;
            if (reset) {
                reset=false;
                reset_street(&eye,&yaw,&pitch,&flying,false);
            } else if (inside) {
                int link=near_inside_door(current_room);
                if ((down&KEY_A) && link>=0) exit_door(link);
                else if (down&KEY_A) {
                    int ni=nearest_talk_npc();
                    if (ni>=0) dlg_begin(ni,&yaw,&pitch);
                    else if (near_bed()) try_sleep();
                }
                else if ((down&KEY_SELECT) && (held&(KEY_L|KEY_R))) exit_door(active_door);
            } else {
                int link=near_outside_door();
                if (down&KEY_A) {
                    if (!flying && link>=0) {
                        if (enter_door(link)) { flying=false; yaw=player.view_yaw; pitch=0; door_cursor=link; }
                    } else if (!flying) {
                        int ni=nearest_talk_npc();
                        if (ni<0 || !dlg_begin(ni,&yaw,&pitch)) reset_street(&eye,&yaw,&pitch,&flying,false);
                    }
                } else if ((down&KEY_SELECT) && (held&KEY_L)) {
                    if (cur_region!=river_region) switch_region(river_region);
                    door_cursor=find_inn_door();
                    teleport_door(door_cursor,&eye,&yaw,&pitch,&flying);
                } else if ((down&KEY_SELECT) && (held&KEY_R) && pack.doors) {
                    door_cursor=(door_cursor+1)%pack.doors;
                    teleport_door(door_cursor,&eye,&yaw,&pitch,&flying);
                } else if (down&KEY_SELECT) {
                    reset_street(&eye,&yaw,&pitch,&flying,true);
                }
            }
            if (dlg.mode==DLG_NONE && !journal_open && !trade.open) {
                if ((down&KEY_B) && !inside) {
                    flying=!flying;
                    if (!flying) {
                        float feet[]={eye.x,eye.y,eye.z-112};
                        osk_player_place(&player,feet,yaw);
                    }
                }
                if (down&KEY_Y) use_maps=!use_maps;
                if (down&KEY_ZL) mist=!mist;
                if (down&KEY_ZR) ripples=!ripples;
                circlePosition c,stick;
                hidCircleRead(&c);
                hidCstickRead(&stick);
#ifdef RW_CAPTURE
                if (debug_walk_frames>0) { c.dx=0; c.dy=156; debug_walk_frames--; }
#endif
                yaw+=dt*2*(axis(stick.dx)+!!(held&KEY_DRIGHT)-!!(held&KEY_DLEFT));
                pitch+=dt*2*(axis(stick.dy)+!!(held&KEY_DUP)-!!(held&KEY_DDOWN));
                pitch=fminf(1.48f,fmaxf(-1.48f,pitch));
                float step=dt*((held&KEY_X) ? 560:300);
                float dx=step*(axis(c.dy)*sinf(yaw)+axis(c.dx)*cosf(yaw));
                float dy=step*(axis(c.dy)*cosf(yaw)-axis(c.dx)*sinf(yaw));
                if (flying) {
                    eye.x=fmaxf(-500000.f,fminf(500000.f,eye.x+dx));
                    eye.y=fmaxf(-500000.f,fminf(500000.f,eye.y+dy));
                    eye.z+=step*(!!(held&KEY_R)-!!(held&KEY_L));
                } else {
                    OskInput input={.lx=axis(c.dx),.ly=axis(c.dy),
                        .buttons=((held&KEY_R)?1:0) | ((held&KEY_X)?2:0),.pressed=!!(down&KEY_R)};
                    player.view_yaw=yaw;
                    player.view_pitch=pitch;
                    osk_player_update(&player,&input,dt,worlds[inside]);
                    float pos[3];
                    osk_player_render_pos(&player,pos);
                    eye=FVec3_New(pos[0],pos[1],pos[2]+112);
                    if (npc_ok) npc_collide_player();
                    if (!inside && pos[2]<-12000) reset=true;
                    if (inside && pos[2]<pack.door[active_door].inside_spawn[2]-512)
                        osk_player_place(&player,pack.door[active_door].inside_spawn,
                                         pack.door[active_door].inside_spawn[5]);
                }
#ifdef RW_PE_TEST
                if (frame<6000)
#endif
                { if (npc_ok) { if (inside) inpc_update(dt); else npc_update(dt); } }
                bool crossed=false;
                if (!inside && cur_region>=0) {
                    float px=flying?eye.x:player.pos[0], py=flying?eye.y:player.pos[1];
                    int want=region_cross_target(px,py,flying?NULL:player.vel);
                    if (want>=0 && want!=cur_region) {
                        float feet_z=flying?eye.z-112.f:player.pos[2];
                        if (switch_region(want)) {
                            crossed=true;
                            float cx=px, cy=py; region_clamp_point(cur_region,&cx,&cy);
                            float gz=rw_floor(floor_map,cx,cy);
                            if (!solitude && gz!=RW_BLOCKED && !flying) feet_z=(float)gz+2.f;
                            float feet[3]={cx,cy,feet_z};
                            osk_player_place(&player,feet,yaw);
                            if (flying) eye=FVec3_New(cx,cy,eye.z);
                            else { eye=FVec3_New(cx,cy,player.pos[2]+112.f); }
                        }
                    } else if (want<0) {
                        float cx=px, cy=py; region_clamp_point(cur_region,&cx,&cy);
                        if (cx!=px || cy!=py) {
                            float feet[3]={cx,cy,flying?eye.z-112.f:player.pos[2]};
                            osk_player_place(&player,feet,yaw);
                            if (flying) eye=FVec3_New(cx,cy,eye.z);
                        }
                    }
                }
                if (!crossed && !inside && !flying && cur_region>=0) {
                    int pt=region_prefetch_target(player.pos[0],player.pos[1],player.vel);
                    // Solitude has only one neighbour; keep it through stops and turns.
                    if (pt==warm.target) warm.idle_frames=0;
                    else if ((warm.active || warm.ready) &&
                             (pt>=0 || (!solitude && !warm.returning && ++warm.idle_frames>15)))
                        warm_cancel();
                    if (!warm.active && !warm.ready && pt>=0 && pt!=cur_region) warm_begin(pt);
                }
            }
        }
        int talk_npc=-1;
        prompt[0]=0;
        ui_prompt_bed=false;
        if (sleep_open) {
            snprintf(prompt,sizeof(prompt),"Sleep: A/B close");
        } else if (trade.open) {
            snprintf(prompt,sizeof(prompt),"Trade: A buy/sell  X mode  B exit");
        } else if (journal_open) {
            snprintf(prompt,sizeof(prompt),"Journal: X tab  L/B close");
        } else if (dlg.mode!=DLG_NONE) {
            talk_npc=dlg.npc;
            if (talk_npc>=0 && talk_npc<DLG_COUNT)
                snprintf(prompt,sizeof(prompt),"Talking: %s (B: leave)",npc_ascii_name(talk_npc));
        } else if (!reset && inside) {
            int link=near_inside_door(current_room);
            if (link>=0) snprintf(prompt,sizeof(prompt),"A: Exit");
            else {
                talk_npc=nearest_talk_npc();
                if (talk_npc>=0) snprintf(prompt,sizeof(prompt),"A: Talk to %s",npc_ascii_name(talk_npc));
                else if (near_bed()) {
                    ui_prompt_bed=true;
                    snprintf(prompt,sizeof(prompt),"A: Sleep%s",jr.rented?"":" (rent room first)");
                }
            }
        } else if (!reset) {
            int link=near_outside_door();
            if (!flying && link>=0) snprintf(prompt,sizeof(prompt),"A: Enter %s",pack.door[link].name);
            else if (!flying) {
                talk_npc=nearest_talk_npc();
                if (talk_npc>=0) snprintf(prompt,sizeof(prompt),"A: Talk to %s",npc_ascii_name(talk_npc));
            }
        }
        acquire();
        if (solitude) city_sample(frame,frame_tick);
        if (solitude && !inside && frame>11) city_budget();
#ifdef RW_CAPTURE
        if (solitude && (frame==233 || frame==236 || frame==239)) {
            char path[64];
            snprintf(path,sizeof(path),"sdmc:/paving37-%u.bgr",frame);
            capture(path);
        }
        if (solitude && (frame==230 || frame==470 || frame==710 || frame==830)) {
            char msg[160];
            snprintf(msg,sizeof(msg),"City capture %u xyz %.0f %.0f %.0f grounded %d GPU %.2f draws %d tris %d pages %d",
                     frame,eye.x,eye.y,eye.z,player.grounded,C3D_GetDrawingTime(),calls,triangles,resident);
            record(msg,false);
            snprintf(msg,sizeof(msg),"sdmc:/city36-%u.bgr",frame);
            capture(msg);
        }
        if (!solitude) {
#ifdef RW_BORDER_TEST
        if (frame==139) capture("sdmc:/rw36-solid.bgr");
        if (frame==159) capture("sdmc:/rw36-surface.bgr");
        if (frame==179) capture("sdmc:/rw-street.bgr");
#else
        if (frame==139) capture("sdmc:/rw-street.bgr");
#endif
        if (frame==269) capture("sdmc:/rw-bridge.bgr");
        if (frame==590) capture("sdmc:/rw-inn.bgr");
        }
#endif
        // Start on the hardware-tested solid path. Isolate LAND and actor
        // texture fetches before adding any optional passes or page I/O.
        const char *stage=NULL;
        switch (frame) {
            case 0: stage="clear"; break;
            case 1: stage="solid LAND"; break;
            case 2: stage="solid actors"; break;
            case 3: stage="UI"; break;
            case 5: if (use_maps) stage="LAND textures"; break;
            case 8: if (use_maps) stage="actor textures"; break;
            case 11: stage="streaming"; break;
            case 90: if (!basic_video) { mist=true; stage="fog"; } break;
            case 105: if (!basic_video) stage="sky"; break;
            case 120: if (!basic_video) stage="water"; break;
            case 135: if (fx_video) stage="solid horizon"; break;
            case 150: if (fx_video) stage="surface horizon"; break;
            case 165: if (fx_video) stage="cards"; break;
        }
        if (stage) {
            submitted=stage;
            char msg[144];
            snprintf(msg,sizeof(msg),"GPU frame %u: %s, maps %d fog %d pages %d (%u/%u/%u)",
                     frame,stage,use_maps && frame>=5,mist,resident,gpu_clear,gpu_draw,gpu_copy);
            record(msg,false);
        }
        if (frame==12) record("Scene running",false);
        if (frame==121 && !basic_video) record("Sky and water running",false);
        if (frame==166 && fx_video) record("Effects running",false);
        Slot *pending=inside || frame<11 ? NULL : reserve_page(eye);
        Camera cam=camera(eye,yaw,pitch);
        calls=triangles=0;
        C3D_RenderTargetClear(top,C3D_CLEAR_ALL,inside ? 0x221b16ff:0xbdd4e8ff,0);
        C3D_FrameDrawOn(top);
        if (!inside && !basic_video) {
            if (frame>=105) draw_sky(&cam);
            if (fx_video && frame>=135) draw_horizon(&cam,frame>=150,frame>=165);
#ifdef RW_CAPTURE
            if (frame==138 || frame==268 || frame==3739 || frame==3951 || frame==4009 || frame==4055) {
                char stat[160];
                snprintf(stat,sizeof(stat),"Horizon frame %u: %d terrain tris, %d trees %d buildings, eye %.0f %.0f %.0f",
                         frame,hz_triangles,hz_trees,hz_buildings,eye.x,eye.y,eye.z);
                record(stat,false);
            }
#endif
        }
        bool saved_maps=use_maps;
        if (frame<5) use_maps=false;
        if (frame) landscape(&cam);
        if (frame<8) use_maps=false;
        if (frame>=2) draw_npcs(&cam);
        use_maps=saved_maps;
        if (!inside && !basic_video && frame>=120) draw_river(&cam,(now-start)*.001f);
        if (frame>=3) draw_ui(talk_npc);
        C3D_FrameEnd(GX_CMDLIST_FLUSH);
        if (pending) {
            u64 tick=svcGetSystemTick();
            // At ~5 MiB/s a full detail read takes 13 ms. Shorten it on
            // busy frames, especially when rebuilding the horizon. Keep
            // progress even with an expensive view and resume at loaded.
            u64 elapsed=tick-frame_tick;
            u32 limit=elapsed>SYSCLOCK_ARM11/40 ? 8192 :
                      elapsed>SYSCLOCK_ARM11/60 ? 32768 : 65536;
            stream(pending,limit);
            io_max=fmaxf(io_max,(svcGetSystemTick()-tick)*(1000.f/SYSCLOCK_ARM11));
        }
        if (!inside && warm.active) {
            // Share the frame with CPU work and foreground detail streaming.
            // Leave ~7 ms for the last 32 KiB transaction before VBlank.
            const u64 deadline=frame_tick+(u64)SYSCLOCK_ARM11*26/1000;
            ++warm.frames;
            while (warm.active && svcGetSystemTick()<deadline && warm_step()) {}
        }
        // Optional culling metadata uses slack after both streaming queues.
        u64 budget=svcGetSystemTick()+SYSCLOCK_ARM11/500;
        u64 cutoff=frame_tick+(u64)SYSCLOCK_ARM11*31/1000;
        if (budget>cutoff) budget=cutoff;
        if (inside) clusters_step(&room_clusters,room_mesh,budget);
        else for (int i=0;i<RW_SLOTS;++i) clusters_step(&slots[i].clusters,slots[i].data,budget);
        ++frame; ++frames;
        if (now-sample>=500) {
            printf("\x1b[7;1H%5.1f FPS  CPU %5.1f GPU %5.1f ms \n%4d draws   %7d triangles\n"
                   "%s  maps %d fog %d ripple %d \nPages %d/%d   swaps %4d   max %4.0fms\n"
                   "X %.0f  Y %.0f  Z %5.0f   \n",
                   frames*1000.f/(now-sample),C3D_GetProcessingTime(),C3D_GetDrawingTime(),
                   calls,triangles,flying ? "Fly " : player.swimming ? "Swim" : player.grounded ? "Walk":"Air ",use_maps,mist,ripples,resident,RW_SLOTS,swaps,
                   worst,eye.x,eye.y,eye.z);
            printf("%-39s\n",prompt);
            printf("PE %-14s %4d faces     \n",!pe_ready?"missing":!pe_mode?"off":
                   pe_pause?"cooldown":pe_mode==1?"Catmull-Clark":"Loop",pe_faces);
            if (frame<100 || (frame%120)<frames) {
                char msg[208];
                snprintf(msg,sizeof(msg),"%.1f fps CPU %.2f GPU %.2f max %.0f draws %d tris %d pages %d swaps %d xyz %.0f %.0f %.0f maps %d fog %d ripple %d streamMax %.2f culled %u splits %u",
                    frames*1000.f/(now-sample),C3D_GetProcessingTime(),C3D_GetDrawingTime(),worst,
                    calls,triangles,resident,swaps,eye.x,eye.y,eye.z,use_maps,mist,ripples,io_max,culled_tris,extra_splits);
                record(msg,false);
            }
            frames=0; sample=now; worst=io_max=0;
        }
    }
    acquire();
    C3D_FrameEnd(GX_CMDLIST_FLUSH);
}

int main(void) {
    boot_time=osGetTime();
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    osSetSpeedupEnable(true);
    hidScanInput();
    basic_video=(hidKeysHeld()&KEY_L)!=0;
    fx_video=!basic_video && (hidKeysHeld()&KEY_R)!=0;
#if defined(RW_FX_TEST) || defined(RW_PE_TEST)
    fx_video=true;
    basic_video=false;
#endif
    use_maps=!basic_video;
    mist=false;
    if (!(hidKeysHeld()&KEY_X)) {
        FILE *city=fopen("sdmc:/3ds/Solitude37/regions.bin","rb");
        if (city) { solitude=true; fclose(city); }
    }
    record(solitude?"Solitude stress test 37 (30 FPS)":"Whiterun Valley test 37 (LAND horizon, 30 FPS)",true);
    record(basic_video?"Basic video":fx_video?"Full horizon":"Sky and water",false);
    {
        char mem[160];
        snprintf(mem,sizeof(mem),"Memory type %u: app %lu KiB, sys %lu KiB, base %lu KiB",
                 (unsigned)osGetApplicationMemType(),
                 (unsigned long)(osGetMemRegionSize(MEMREGION_APPLICATION)/1024),
                 (unsigned long)(osGetMemRegionSize(MEMREGION_SYSTEM)/1024),
                 (unsigned long)(osGetMemRegionSize(MEMREGION_BASE)/1024));
        record(mem,false);
    }
    printf("OpenSK / Riverwood\n");
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) { gfxExit(); return 1; }
    gspSetEventCallback(GSPGPU_EVENT_PSC0,on_clear,NULL,false);
    gspSetEventCallback(GSPGPU_EVENT_P3D,on_draw,NULL,false);
    gspSetEventCallback(GSPGPU_EVENT_PPF,on_copy,NULL,false);
    top=C3D_RenderTargetCreate(240,400,GPU_RB_RGBA8,GPU_RB_DEPTH24_STENCIL8);
    bool ok=top && init_program(&solid,_binary_startup_shbin_start,_binary_startup_shbin_end) &&
        init_program(&mapped,_binary_world_shbin_start,_binary_world_shbin_end) &&
        init_program(&surface,_binary_surface_shbin_start,_binary_surface_shbin_end) &&
        init_program(&cards,_binary_cards_shbin_start,_binary_cards_shbin_end) &&
        load_registry() && load_globals() && load_region(river_region) && environment() && init_ui();
    if (ok) {
        pe_ready=fx_video && !solitude && load_patches();
        record(pe_ready?"PE32 ready":"PE32 unavailable, base mesh",false);
        C3D_RenderTargetSetOutput(top,GFX_TOP,GFX_LEFT,GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
            GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
        C3D_CullFace(GPU_CULL_NONE);
        run();
    } else {
        status("Load failed. Check Riverwood-boot.txt. START exits");
        while (aptMainLoop()) {
            hidScanInput();
            if (hidKeysDown()&KEY_START) break;
            gspWaitForVBlank();
        }
    }
    free_ui();
    for (int i=0;i<DLG_COUNT;++i) if (pe[i].weights) linearFree(pe[i].weights);
    if (refine.initialized) shaderProgramFree(&refine.program);
    if (refine.shader) DVLB_Free(refine.shader);
    unload_region();
    unload_journal();
    unload_dialogues();
    unload_npcs();
    if (mounted) romfsExit();
    if (sky) linearFree(sky);
    if (sky_uv) linearFree(sky_uv);
    if (water_uv) linearFree(water_uv);
    horizon_free();
    if (clouds.data) C3D_TexDelete(&clouds);
    if (water_tex.data) C3D_TexDelete(&water_tex);
    if (waves) linearFree(waves);
    if (wave_indices) linearFree(wave_indices);
    if (coarse) linearFree(coarse);
    if (solid.initialized) shaderProgramFree(&solid.program);
    if (mapped.initialized) shaderProgramFree(&mapped.program);
    if (surface.initialized) shaderProgramFree(&surface.program);
    if (surface.shader) DVLB_Free(surface.shader);
    if (cards.initialized) shaderProgramFree(&cards.program);
    if (cards.shader) DVLB_Free(cards.shader);
    if (solid.shader) DVLB_Free(solid.shader);
    if (mapped.shader) DVLB_Free(mapped.shader);
    C3D_Fini();
    gfxExit();
    return ok ? 0:1;
}
