#include <3ds.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "app/app.h"
#include "app/quality.h"
#include "actor/actor.h"
#include "actor/nav.h"
#include "audio/device.h"
#include "dialogue/dialogue.h"
#include "game/player_body.h"
#include "ui/ui.h"
#include "core/log.h"
#include "core/heap.h"
#include "core/profile.h"
#include "platform/platform.h"
#include "platform/file.h"
#include "platform/ctr/timing.h"
#include "platform/ctr/anim148.h"
#include "profile144.h"
#include "core146.h"
Actor144 actor144;
int sample144;
static bool profile144;
static bool animation148;
static bool geometry149,kick150,pipeline161,skin163;
static bool probe151,probeOff151;
static bool gpu_probe107;
static bool probe109,shots109;
bool npc111;
static bool clouds_in_vram111;
static bool vram111,depth111,horizon111,parallel111;
static bool short112,order112,probe112;
static bool cull114,particles114;
static bool pin128,stable129,compact130;
static bool uv169;
static bool pages170;
static bool cities171,skin172;
static bool gpu173;
int rag175,sun175;
int lookup176;
unsigned aliasHits176,aliasMiss176,refSkips176,abilityHits176,checks176,errors176;
unsigned ragFrames175,ragJobs175,sunMiss175,sunFallback175;
static bool seams131;
static bool unlocked139,shortPoll141;
static unsigned polls141;
#include "plants138.h"
unsigned mode138;
Stats138 stats138;
const OskMeshHeader *templates138[TYPES138];
static bool matrices132,lighting135;
int idle133,gaze134;
unsigned skipped133,blended133,deferred134;
static unsigned pinned128,held129,packed130,draws130;
bool decor126,grass127;
unsigned rocks126,detail126,thinned127;
static unsigned grassParts127,grassVertices127,grassTris127,duplicates127;
static bool overlap118,attributes119,sort120,residency121;
static u64 wait118;
static unsigned late118;
bool routing122;
unsigned queries122,visited122;
extern unsigned range_hits122,range_misses122;
static unsigned earlyDraws111,staticJobs111,skinJobs111;
static void options111(void) {
    if (gpu_probe107) return;
    FILE *fp=fopen("sdmc:/OpenSK111.cfg","rb");
    if (!fp) return;
    char opts[32]={0};
    fgets(opts,sizeof opts,fp);
    fclose(fp);
    unlocked139=strchr(opts,'9')!=NULL;
    ctr_mode160=strchr(opts,'b')?2:strchr(opts,'a')?1:0;
    profile144=strchr(opts,'4')!=NULL;
    ctr_profile147=profile144;
    ctr_mixer3_requested=strchr(opts,'3')!=NULL;
    animation148=strchr(opts,'5')!=NULL;
    geometry149=animation148 && strchr(opts,'1')!=NULL;
    kick150=strchr(opts,'2')!=NULL;
    pipeline161=geometry149 && kick150 && strchr(opts,'c')!=NULL;
    skin163=strchr(opts,'o')!=NULL;
    uv169=strchr(opts,'u')!=NULL;
    cities171=strchr(opts,'r')!=NULL;
    skin172=geometry149 && strchr(opts,'s')!=NULL;
    gpu173=skin172 && strchr(opts,'m')!=NULL;
    rag175=animation148 && strchr(opts,'d')!=NULL;
    sun175=strchr(opts,'v')!=NULL;
    lookup176=strchr(opts,'z')?2:strchr(opts,'q')?1:0;
    pages170=pipeline161 && strchr(opts,'p')!=NULL && !uv169 && !strchr(opts,'U') && !strchr(opts,'E');
    probe151=strchr(opts,'0')!=NULL;
    OSK_LOGI("CTR149 geometry %u kick150 %u",geometry149,kick150);
    OSK_LOGI("CTR145 requested %u",ctr_mixer3_requested);
    OSK_LOGI("CTR144 enabled %u",profile144);
    shortPoll141=strchr(opts,'6')!=NULL;
    OSK_LOGI("CTR139 unlocked %u poll_us %u",unlocked139,shortPoll141?100:500);
    vram111=strchr(opts,'V')!=NULL;
    depth111=strchr(opts,'Z')!=NULL;
    horizon111=strchr(opts,'H')!=NULL;
    parallel111=strchr(opts,'P')!=NULL;
    overlap118=strchr(opts,'T')!=NULL;
    parallel111|=overlap118;
    attributes119=strchr(opts,'K')!=NULL;
    sort120=strchr(opts,'R')!=NULL;
    residency121=strchr(opts,'M')!=NULL;
    routing122=strchr(opts,'Q')!=NULL;
    OSK_LOGI("CTR122 overlap %u attributes %u radix %u residency %u routing %u",
             overlap118,attributes119,sort120,residency121,routing122);
    npc111=strchr(opts,'N')!=NULL;
    cull114=strchr(opts,'C')!=NULL;
    particles114=strchr(opts,'B')!=NULL;
    decor126=strchr(opts,'D')!=NULL;
    grass127=strchr(opts,'G')!=NULL;
    pin128=geometry149 || (strncmp(opts,"OFF",3)!=0 && strchr(opts,'F')!=NULL);
    stable129=strchr(opts,'L')!=NULL;
    compact130=strchr(opts,'U')!=NULL;
    seams131=strchr(opts,'J')!=NULL;
    mode138=strchr(opts,'8')?2:strchr(opts,'7')?1:0;
    OSK_LOGI("CTR138 mode %u",mode138);
    matrices132=strchr(opts,'X')!=NULL;
    idle133=strchr(opts,'Y')!=NULL;
    gaze134=strchr(opts,'W')!=NULL;
    lighting135=strchr(opts,'E')!=NULL;
    OSK_LOGI("CTR135 matrices %d idle %d gaze %d light %d",matrices132,idle133,gaze134,lighting135);
    OSK_LOGI("CTR131 seams %d",seams131);
    OSK_LOGI("CTR130 pin %d stable %d compact %d",pin128,stable129,compact130);
    OSK_LOGI("CTR127 decor %d grass %d",decor126,grass127);
    short112=strchr(opts,'S')!=NULL;
    order112=strchr(opts,'I')!=NULL;
    probe112=!strcmp(opts,"A") || !strcmp(opts,"A\n") || !strcmp(opts,"A\r\n");
    OSK_LOGI("CTR111 VRAM %d earlyZ %d horizon %d parallel %d NPC %d",
             vram111,depth111,horizon111,parallel111,npc111);
}
enum { CULL109=1, ETC109=2, CLIP109=4, CORE109=8 };
static unsigned flags109;
static struct { unsigned culled_batches,compressed,clipped,removed,jobs; } work109;
enum { FULL107, NO_SKIN107, NO_STATIC107, NO_LAND107, NO_PARTICLES107, NO_TEXTURE107, NO_HORIZON107 };
static unsigned omit107;
#include "land_gpu.h"

// Streamed handles live on the CPU until copied into the current PICA frame.
static unsigned live,terrain;
static void *reserve(void *user,u32 size,void **cookie) {
    *cookie=linearMemAlign(size,128);
    if (*cookie) ++live;
    return *cookie;
}
/* Generated OSKM data is CPU input, not a PICA vertex buffer. Keep the
 * original, preview and replacement heads off the fragmented linear heap. */
static void *generated95[128];
static u32 spill96[128],spill_bytes96;
void *ctr95_generated_mesh(u32 size,void **cookie) {
    for (unsigned i=0;i<sizeof generated95/sizeof *generated95;i++) {
        if (generated95[i]) continue;
        void *p=memalign(128,size);
        if (!p) break;
        ++live;
        return *cookie=generated95[i]=p;
    }
    return reserve(NULL,size,cookie);
}
/* A large building may not fit in any single free linear range after
 * travel. Stream it into CPU memory; prepare_models copies it to PICA.
 * Keep half the tracking slots reserved for generated heads. */
static void *reserve_mesh96(void *user,u32 size,void **cookie) {
    /* The CPU reads these source meshes. Under pressure keep the last 2 MiB
       of linear space for PICA uploads; retain the existing 3 MiB spill cap. */
    bool prefer_heap=size>=16384 && linearSpaceFree()<2u*1024*1024+size &&
                     size<=3u*1024*1024-spill_bytes96;
    void *p=prefer_heap?NULL:reserve(user,size,cookie);
    if (p || size>3u*1024*1024-spill_bytes96) return p;
    for (unsigned i=128;i-->64;) {
        if (generated95[i]) continue;
        p=memalign(128,size);
        if (!p) break;
        spill96[i]=size;
        spill_bytes96+=size;
        ++live;
        return *cookie=generated95[i]=p;
    }
    return prefer_heap?reserve(user,size,cookie):NULL;
}
static void cancel(void *user,void *cookie) {
    if (!cookie) return;
    --live;
    for (unsigned i=0;i<sizeof generated95/sizeof *generated95;i++) {
        if (cookie!=generated95[i]) continue;
        spill_bytes96-=spill96[i];
        spill96[i]=0;
        generated95[i]=NULL;
        free(cookie);
        return;
    }
    linearFree(cookie);
}
static void release(void *user,u32 id) { invalidate_mesh(id); cancel(user,(void *)(uintptr_t)id); }
static u32 mesh(void *user,void *p,const OskMaterialTextures *m) {
    hint158(p);
    return (uintptr_t)p;
}
static u32 tex(void *user,void *p,u32 mip) { return (uintptr_t)p; }
static u32 land(void *user,void *p,const u32 layers[4][5]) { ++terrain; return (uintptr_t)p; }
static const OskGpuApi ctr_gpu={
    .mesh_alloc=reserve_mesh96,.mesh_alloc_cancel=cancel,.mesh_create=mesh,.mesh_destroy=release,
    .texture_alloc=reserve,.texture_alloc_cancel=cancel,.texture_create=tex,.texture_destroy=release,
    .terrain_alloc=reserve,.terrain_alloc_cancel=cancel,.terrain_create=land,.terrain_destroy=release
};
static void report(const char *msg) {
    printf("%s\n",msg);
    gfxFlushBuffers();
    OSK_LOGI("CTR91 %s",msg);
    osk_log_flush();
}
static bool save_test(bool load) {
    const char *path="sdmc:/3ds/OpenSK/probe.sav";
    const u32 cap=2u<<20;
    void *buf=linearAlloc(cap);
    if (!buf) return false;
    static u32 n;
    OskResult r=OSK_ERR_FORMAT;
    if (!load) {
        n=osk_app_save_state(buf,cap,NULL,NULL,NULL);
        OskSaveImage image;
        if (n && osk_save_parse(buf,n,&image)==OSK_OK &&
            osk_save_find(&image,OSK_SAVE_CHUNK_QUEST,NULL,NULL) &&
            osk_save_find(&image,OSK_SAVE_CHUNK_INVENTORY,NULL,NULL) &&
            osk_save_find(&image,OSK_SAVE_CHUNK_COMBAT,NULL,NULL))
            r=osk_save_write_file(path,buf,n);
    } else {
        osk_app_load_check(1);
        if (osk_save_read_file(path,buf,cap)==n) r=osk_app_load_state(buf,n);
    }
    char msg[100];
    snprintf(msg,sizeof msg,"%s %lu bytes result %d",load?"load":"save",(unsigned long)n,r);
    report(msg);
    linearFree(buf);
    return r==OSK_OK;
}
bool ctr_bulk_init(void);
unsigned ctr_bulk_stats(OskHeapStats *stats);
static unsigned memory(const char *stage) {
    extern u32 __ctru_heap_size;
    struct mallinfo info=mallinfo();
    OskHeapStats stats;
    unsigned failed=ctr_bulk_stats(&stats);
    char msg[180];
    snprintf(msg,sizeof msg,"%s heap %lu KiB used %lu KiB free %lu KiB linear free %lu KiB bulk peak %lu KiB failures %u",
             stage,(unsigned long)__ctru_heap_size/1024,(unsigned long)info.uordblks/1024,
             (unsigned long)info.fordblks/1024,(unsigned long)linearSpaceFree()/1024,
             (unsigned long)stats.peak_used/1024,failed);
    report(msg);
    return failed;
}
// Match by reference, not slot: streaming can reuse a slot for a different NPC.
typedef struct { u32 ref,package; float x,y; } Track;
static Track track[64];
static unsigned tracked,animated,paths,following,changed_pack;
static float walked;
static u32 walker;
enum { EVENING=209, TALK=269, LAST=TALK+180 };
static bool dialogue_probe(void) {
    for (unsigned i=0;i<tracked;++i) {
        OskActorSimInfo sim;
        u32 ref=track[i].ref;
        if (!osk_actors_sim_info(ref,&sim) || !sim.loaded || !osk_dialogue_begin(ref)) continue;
        const OskDialogueView *v=osk_dialogue_view();
        for (int j=0;j<8 && v->active && v->speaking;++j) {
            osk_dialogue_skip();
            v=osk_dialogue_view();
        }
        bool ok=false;
        if (v->active && v->nchoices) {
            unsigned choices=v->nchoices;
            u32 topic=v->choice_topic[0];
            if (osk_dialogue_choose(0)) {
                v=osk_dialogue_view();
                ok=v->speaking && v->info && v->line && *v->line;
                OSK_LOGI("CTR91 dialogue ref %08lx choices %u topic %08lx info %08lx text bytes %u",
                         (unsigned long)ref,choices,(unsigned long)topic,(unsigned long)v->info,
                         v->line?(unsigned)strlen(v->line):0);
            }
        }
        osk_dialogue_end();
        if (ok) return true;
    }
    return false;
}
static void actors(unsigned frame) {
    const OskActorStats *s=osk_actors_stats();
    const OskNavStats *nav=osk_nav_stats();
    if (s->animated>animated) animated=s->animated;
    if (s->nav_paths>paths) paths=s->nav_paths;
    if (s->path_following>following) following=s->path_following;
    if (frame!=29 && frame!=119 && frame!=EVENING && frame!=TALK) return;
    for (unsigned i=0;i<64 && frame==29;i++) {
        OskActorInfo a;
        OskActorSimInfo sim;
        if (osk_actors_debug_info(i,&a) && !a.dead && a.bone_count &&
            osk_actors_sim_info(a.ref_id,&sim) && sim.loaded && sim.package)
            track[tracked++]=(Track){a.ref_id,sim.package,a.pos[0],a.pos[1]};
    }
    for (unsigned i=0;i<tracked;i++) {
        const Track *t=&track[i];
        OskActorSimInfo sim;
        if (!osk_actors_sim_info(t->ref,&sim)) continue;
        if (frame==EVENING && sim.package && sim.package!=t->package) {
            ++changed_pack;
            OSK_LOGI("CTR91 schedule %08lx noon %08lx evening %08lx",
                     (unsigned long)t->ref,(unsigned long)t->package,(unsigned long)sim.package);
        }
        if (frame==119 && sim.loaded && sim.world==0x3c) {
            float d=hypotf(sim.pos[0]-t->x,sim.pos[1]-t->y);
            if (d>walked && d<2000) { walked=d; walker=t->ref; }
        }
    }
    char msg[196];
    snprintf(msg,sizeof msg,"AI frame %u active %u scheduled %u tracked %u animated %u nav %u cells %u tris paths %u following %u",
             frame+1,(unsigned)s->active,(unsigned)s->sched_loaded,tracked,animated,
             (unsigned)nav->cells_loaded,(unsigned)nav->tris_loaded,paths,following);
    report(msg);
    snprintf(msg,sizeof msg,"NPC %08lx moved %.1f packages changed %u nav failed %lu of %lu",
             (unsigned long)walker,walked,changed_pack,(unsigned long)s->nav_failed,(unsigned long)s->nav_requests);
    report(msg);
}
static u64 pace_requested;
static void pace_30(void) {
    if (walk_unlocked96) { pace_requested=0; return; }
    static u64 last;
    const u64 period=(SYSCLOCK_ARM11+29)/30;
    u64 now=svcGetSystemTick();
    pace_requested=now-last<period?period-(now-last):0;
    while (now-last<period) {
        svcSleepThread((period-(now-last))*1000000000ULL/SYSCLOCK_ARM11+1);
        now=svcGetSystemTick();
    }
    last=now;
}
#include "town.h"
#include "batch.h"
#include "stress.h"
#include "claw.h"
#include "puzzle.h"
#include "dungeon.h"
#include "battle.h"
#include "play.h"
static bool exit_after_run93;
static void simulate(void) {
    if (!ctr_bulk_init()) { report("FAIL bulk heap"); return; }
    OskAppConfig cfg;
    osk_app_default_config(&cfg);
    OskQuality quality;
    osk_quality_preset(&quality,OSK_QUALITY_M1);
    quality.ptc_emitters=128; /* more simultaneous sets, same sprite and fill budgets */
    cfg.quality=&quality;
    cfg.data_root=osk_data_root(); cfg.gpu=&ctr_gpu; cfg.no_audio=0;
    cfg.detail_radius=1; cfg.terrain_radius=2;
    cfg.budget_mesh_mb=16; cfg.budget_texture_mb=2; cfg.budget_terrain_mb=3;
    cfg.budget_collision_mb=2; cfg.max_draws=2048;
    char msg[196];
    // Finish transient SD opens before the engine mounts its long-lived paks.
    FILE *mode=fopen("sdmc:/OpenSK93.mode","r");
    int option=mode?fgetc(mode):0;
    if (gpu_probe107) option='H';
    dialogue_probe93=option=='D';
    ctr_dsp_enabled=option!='J';
    cart_probe96=option=='J' || option=='j' || option=='N';
    city_sound96=option=='s';
    city_cold96=option=='Z';
    walk_unlocked96=option=='U' || option=='u';
    maestro96=option=='u';
    city_walk96=option=='W' || option=='w' || walk_unlocked96;
    walk_turn96=option!='w'?1.22173f:0.f;
    decals143=option=='d';
    meadow138=option=='g' || decals143;
    solitude96=option=='S' || city_sound96 || city_cold96 || city_walk96 || meadow138;
    if (solitude96) {
        cfg.world_form_id=SOLITUDE96;
        const float *spawn=city96[city_cold96?2:0];
        memcpy(cfg.spawn,spawn,sizeof cfg.spawn);
        cfg.spawn_heading=spawn[3]+(city_walk96?walk_turn96:0.f);
        if (meadow138) {
            cfg.world_form_id=0x3c;
            memcpy(cfg.spawn,decals143?probePos143[0]:meadowPos138[0],sizeof cfg.spawn);
            cfg.spawn_heading=0.f;
        }
    }
    helgen_probe95=option=='H' || cart_probe96;
    level_probe95=option=='K';
    dungeon117=option=='I';
    exit_after_run93=mode && (option=='R' || option=='E' || option=='B' || option=='X' || option=='C' || option=='P' || dialogue_probe93);
    if (helgen_probe95 || level_probe95 || solitude96 || dungeon117) exit_after_run93=true;
    if (!mode && getenv("CTR_BENCH")) option=*getenv("CTR_BENCH");
    if (mode) fclose(mode);
    options111();
    clock160("boot");
    probe151=probe151 && (cart_probe96 || dungeon117 || solitude96 || helgen_probe95);
    if (ctr_mixer3_requested) probe146();
    if (cull114) flags109|=CULL109;
    if (particles114) {
        quality.ptc_emitters=160;
        quality.ptc_max=2560; /* keep the existing PICA sprite and fill budgets */
    }
    OSK_LOGI("CTR114 cull %d emitters %u particles %u",cull114,
             (unsigned)quality.ptc_emitters,(unsigned)quality.ptc_max);
    errno=0;
    if (!land_init()) {
        snprintf(msg,sizeof msg,"FAIL PICA %s errno %d",init_step,errno);
        report(msg); return;
    }
    memory("Starting osk_app_init");
    if (adaptive110) cfg.budget_mesh_mb++; /* trade 1 MiB from the map cache */
    if (clouds_in_vram111) cfg.budget_mesh_mb++;
    osk_res_actor_extra_mb(clouds_in_vram111);
    OSK_LOGI("CTR111 mesh budget %u MiB",(unsigned)cfg.budget_mesh_mb);
    OskResult r=osk_app_init(&cfg);
    if (r!=OSK_OK) {
        snprintf(msg,sizeof msg,"FAIL init %d",r);
        report(msg); land_shutdown(); return;
    }
    if (option=='N') {
        /* Probe allocation only. The service decides which hardware channels
           remain available to this process alongside the DSP. */
        Result result=csndInit();
        u32 available=R_SUCCEEDED(result)?csndChannels:0;
        OSK_LOGI("CTR96 CSND init %08lx mask %08lx channels %d",
                 (unsigned long)result,(unsigned long)available,__builtin_popcount(available));
        if (R_SUCCEEDED(result)) csndExit();
    }
    if (memory("osk_app_init OK")) {
        report("FAIL incomplete engine allocation");
        osk_app_shutdown();
        land_shutdown();
        return;
    }
    r=adaptive110?OSK_OK:osk_file_open(&map_file,"sdmc:/3ds/OpenSK/maps58.bin");
    OSK_LOGI("CTR91 maps stream open %d",r);
    if (r!=OSK_OK) {
        report("FAIL maps58.bin"); osk_app_shutdown(); land_shutdown(); return;
    }
    osk_app_undrawn(0);
    if (parallel111 && !init_worker109()) {
        OSK_LOGW("CTR111 worker unavailable, using serial rendering");
        parallel111=false;
    }
    if (option!='T') {
        if (animation148) ctr_anim148_init((cart_probe96 || helgen_probe95 || solitude96 || dungeon117)
                                          && invalid_id146);
        early_gpu=option=='E';
        scale_scene=option=='R' && low_target;
        adaptive93=fe93_was_interactive();
        detail_only=option=='B';
        bool short_run=option=='X' || option=='C' || option=='P' || dialogue_probe93 || level_probe95;
        bool new_game=fe93_was_interactive() && fe93_action()==FE93_ACT_PLAY;
        if (!short_run) start158();
        clock160("play");
        play56(option=='R' || option=='E' || detail_only || short_run || solitude96 || dungeon117,short_run,
               cart_probe96 || new_game);
        stop158();
        clock160("end");
        ctr_anim148_stop();
        osk_app_shutdown();
        memory("engine released");
        osk_log_flush();
        land_shutdown();
        if (!fe93_was_interactive() && !short_run) trace_save();
        memory("shutdown");
        osk_log_flush();
        return;
    }
    bool picture=true;
    float x=0,y=0,z=0,rise=0,dist=0;
    unsigned cells=0,done=0;
    bool ready=false,loaded=false,changed=false,restored=false;
    float saved_hour=0;
    unsigned instances=0;
    bool talked=false,power=false,drawn=false;
    float stamina=0,magicka=0,spent=0,cost=0;
    u32 spell=0;
    for (unsigned tick=0;tick<1500 && done<=LAST && aptMainLoop();++tick) {
        unsigned i=done;
        hidScanInput();
        if (hidKeysDown()&KEY_START) break;
        OskInput input={0};
        if (ready && i>=30 && i<90) input.ly=1;
        if (ready && i==60) input.buttons=input.pressed=OSK_BTN_TRIANGLE;
        if (ready && i==TALK+5 && !osk_app_combat_info()->weapon_drawn)
            input.buttons=input.pressed=OSK_BTN_SQUARE;
        if (ready && ((i>=TALK+45 && i<TALK+68) || (i>=TALK+120 && i<TALK+165))) {
            input.buttons=OSK_BTN_R;
            if (i==TALK+45 || i==TALK+120) input.pressed=OSK_BTN_R;
        }
        osk_prof_frame_begin();
        const OskAppFrame *f=osk_app_frame(&input,1.f/30);
        osk_prof_frame_end();
        if (!f) break;
        const float *p=f->player_pos;
        ready=f->transition==OSK_APP_TRANSITION_NONE && !osk_app_ground_pending();
        if (!ready) {
            pace_30();
            continue;
        }
        if (i==29) { x=p[0]; y=p[1]; z=p[2]; }
        if (i>=30 && i<120) {
            dist=hypotf(p[0]-x,p[1]-y);
            if (i>=60) rise=fmaxf(rise,p[2]-z);
        }
        cells=f->collision_cells;
        picture &= land_draw(f);
        if (i==419) picture &= land_capture("sdmc:/land56c.bgr");
        if (i<120) {
            if (i==29 || i==109) picture&=land_capture(i==29?"sdmc:/land56a.bgr":"sdmc:/land56b.bgr");
            if (i==119) {
                snprintf(msg,sizeof msg,"PICA frames %u draws %u capture %d",screen.frames,screen.draws,picture);
                report(msg);
                snprintf(msg,sizeof msg,"models frames %u parts %u triangles %u",screen.model_frames,screen.parts,screen.tris);
                report(msg);
                snprintf(msg,sizeof msg,"diffuse %u alpha-test %u",screen.mapped,screen.cutouts);
                report(msg);
                picture &= screen.model_frames>=60 && screen.mapped && screen.cutouts;
            }
        }
        actors(i);
        instances=osk_app_static_collision(NULL,NULL,NULL,NULL);
        if (i%30==29 || !i) {
            const OskAppCombatInfo *c=osk_app_combat_info();
            snprintf(msg,sizeof msg,"frame %u xyz %.1f %.1f %.1f cells %u land %u hp %.0f hour %.3f linear %lu KiB",
                     i+1,p[0],p[1],p[2],cells,terrain,c?c->av[0]:-1,f->hour,(unsigned long)linearSpaceFree()/1024);
            report(msg);
        }
        if (i==119) {
            memory("before save");
            saved_hour=f->hour;
            if (!save_test(false)) break;
            osk_app_set_time(20.f);
        }
        if (i==EVENING) {
            changed=fabsf(f->hour-20.f)<.1f && fabsf(f->hour-saved_hour)>1.f;
            snprintf(msg,sizeof msg,"clock before reload %.3f (saved %.3f)",f->hour,saved_hour);
            report(msg);
            loaded=save_test(true);
            if (!loaded) break;
            ready=false;
        }
        if (i==TALK) {
            restored=changed && fabsf(f->hour-saved_hour)<.2f;
            talked=dialogue_probe();
            report(talked?"Dialogue OK":"Dialogue missing response");
        }
        if (i>TALK) {
            const OskAppCombatInfo *c=osk_app_combat_info();
            if (i==TALK+44) { drawn=c->weapon_drawn; stamina=c->av[2]; }
            if (i>TALK+44 && i<=TALK+105) {
                power|=c->action==OSK_BODY_ACT_POWER;
                spent=fmaxf(spent,stamina-c->av[2]);
            }
            if (i==TALK+105) {
                const OskUiMagic *magic=osk_app_ui_magic();
                OskUiSpell spells[32];
                unsigned n=magic?magic->list(spells,32):0;
                for (unsigned j=0;j<n && j<32;j++) if (spells[j].kind==OSK_UI_SPELL) {
                    spell=spells[j].form;
                    magic->select(spell,0);
                    break;
                }
                magicka=c->av[1];
            }
            if (i>TALK+105) cost=fmaxf(cost,magicka-c->av[1]);
            if (i==LAST) {
                snprintf(msg,sizeof msg,"combat drawn %d power %d stamina used %.1f spell %08lx magicka used %.1f",
                         drawn,power,spent,(unsigned long)spell,cost);
                report(msg);
            }
        }
        ++done;
        pace_30();
    }
    bool extra=done==LAST+1 && save_test(true) && batch();
    bool passed=done==LAST+1 && save_test(true) && town();
    snprintf(msg,sizeof msg,"Town %s steps %u",passed?"OK":"failed",steps);
    report(msg);
    if (passed) {
        bool journal=claw();
        bool restored_world=stress();
        bool barrow=restored_world && dungeon();
        bool shield=barrow && battle();
        snprintf(msg,sizeof msg,"journal %d stress %d barrow %d shield %d",journal,restored_world,barrow,shield);
        report(msg);
        passed=journal && restored_world && barrow && shield;
    }
    snprintf(msg,sizeof msg,"continuous %u/%u land %u/%u empty %u",screen.submitted,done+steps,screen.textured,screen.draws,screen.empty);
    report(msg);
    snprintf(msg,sizeof msg,"interior frames %u empty %u",screen.room_frames,screen.room_empty);
    report(msg);
    picture &= screen.submitted==done+steps && screen.textured>0 && screen.textured==screen.draws &&
               screen.room_frames && !screen.room_empty;
    OSK_LOGI("CTR91 cached %u parts %u batches %u coarse %u",screen.hits,screen.parts,screen.batches,screen.lods);
    OSK_LOGI("CTR91 residents submitted %u live poses %u",resident_draws,resident_live);
    picture &= resident_draws>0;
    memory("before shutdown");
    osk_app_shutdown();
    land_shutdown();
    unsigned failed=memory("shutdown");
    snprintf(msg,sizeof msg,"%s frames %u moved %.1f rise %.1f static %u live %u IO errors %lu",
             picture && screen.frames>=100 && extra && passed && talked && loaded && restored && cells && instances && rise>10 && dist>10 && isfinite(dist) &&
             animated && paths && following && walked>10 && changed_pack && drawn && power && spent>0 && spell && cost>0 &&
             !failed && !live && !osk_file_read_errors()?"PASS":"FAIL",
             done+steps,dist,rise,instances,live,(unsigned long)osk_file_read_errors());
    report(msg);
}
int main(void) {
    gfxInitDefault();
    consoleInit(GFX_BOTTOM,NULL);
    hidScanInput();
    u32 benchmark=hidKeysHeld()&(KEY_L|KEY_R);
    gpu_probe107=benchmark==(KEY_L|KEY_R);
    probe109=gpu_probe107 && (hidKeysHeld()&KEY_X);
    if (gpu_probe107) printf("GPU test: cart + crowd. START cancels.\n");
    if (benchmark==KEY_L || benchmark==KEY_R) {
        printf("Benchmark %s\n",benchmark==KEY_L?"baseline":"optimized");
        setenv("CTR_BENCH",benchmark==KEY_L?"B":"R",1);
    }
    printf("OpenSK: Skyrim - Loading, please wait\n");
    gfxFlushBuffers();
    gfxSwapBuffers();
    gspWaitForVBlank();
    osSetSpeedupEnable(true);
    setenv("OSK_VISUAL_TIMEOUT_S","4",1);
    ctr_game_tls=getThreadLocalStorage();
    osk_file_mark_game_thread();
    osk_log_set_file(probe109?"sdmc:/OpenSK-GPU109.txt":gpu_probe107?"sdmc:/OpenSK-GPU107.txt":"sdmc:/OpenSK93.txt");
    if (!fe93_boot()) {
        osk_log_shutdown();
        gfxExit();
        return 0;
    }
    bool interactive=fe93_was_interactive();
    simulate();
    if (interactive || exit_after_run93) {
        gfxExit();
        free151();
        OSK_LOGI("CTR93 exit graphics released");
        osk_log_shutdown();
        return 0;
    }
    osk_log_shutdown();
    printf("START: exit\n");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown()&KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
    free151();
    return 0;
}
