#include <sys/stat.h>
#include "core/frame.h"
#include "audio/audio.h"
#include "game/settings.h"
#include "quest/quest.h"
extern void osk_q_visual(OskQuestSys *,u32,u32,u32,f32);
static const u32 camera93_forms[]={0x5592d,0xb94ed,0xb94fc};
#include "audio/soundscape.h"
static void audio_stats_log(const char *tag) {
    extern void ctr_audio_report_output(void);
    ctr_audio_report_output();
    const OskWorldStats *ws=osk_world_stats();
    const OskResStats *rs=ws->res;
    struct mallinfo mi=mallinfo();
    OskHeapStats pool;
    unsigned failed=ctr_bulk_stats(&pool);
    OSK_LOGI("CTR96 memory KiB cells %u/%u stalls %u meta %u frame peak %u failures %u heap used %u bulk free %u largest %u failures %u",
             (unsigned)(ws->cell_heap_used>>10),(unsigned)(ws->cell_heap_reserved>>10),
             (unsigned)ws->cell_heap_stalls,(unsigned)(rs->meta_heap_used>>10),
             (unsigned)(osk_frame_peak()>>10),(unsigned)osk_frame_failures(),(unsigned)mi.uordblks>>10,
             (unsigned)(pool.free>>10),(unsigned)(pool.largest_free>>10),failed);
    OSK_LOGI("CTR96 crowd peak minimum %u/%u omitted %u texture skips %u alloc failures %u cmd %.3f",
             skin_peak_v96,skin_peak_i96,skin_drops96,skin_texture96,alloc_fail96,skin_cmd_peak);
    OskAudioStats a;
    OskSoundscapeStats s;
    memset(&a,0,sizeof a); memset(&s,0,sizeof s);
    osk_audio_get_stats(&a);
    osk_soundscape_get_stats(&s);
    OSK_LOGI("CTR96 mixer %s grains %u total_us %llu peak_us %u",tag,
             (unsigned)a.grains,(unsigned long long)a.mix_us_total,(unsigned)a.mix_us_peak);
    OSK_LOGI("CTR91 audio %s voices %u streams %u underruns %u dropped %u rejected %u errors %u loads %u grains %u cache %u KiB memory %u/%u KiB | beds %u steps %u music %s/%s",
             tag,(unsigned)a.active_voices,(unsigned)a.active_streams,(unsigned)a.underruns,
             (unsigned)a.dropped_commands,(unsigned)a.rejected_plays,(unsigned)a.device_errors,
             (unsigned)a.load_errors,(unsigned)a.grains,(unsigned)(a.cache_bytes/1024),
             (unsigned)(a.memory_used/1024),(unsigned)(a.memory_bytes/1024),
             (unsigned)s.beds_active,(unsigned)s.footsteps,s.music_type?s.music_type:"-",s.music_track?s.music_track:"-");
}
static void stick56(circlePosition p,float *x,float *y) {
    float r=hypotf(p.dx,p.dy);
    if (r<=22) return;
    float scale=fminf(1,(r-22)/134.f)/r;
    *x=p.dx*scale; *y=p.dy*scale;
}

static OskInput pad56(u32 held,u32 down,circlePosition move,circlePosition look) {
    static const struct { u32 key,button; } map[]={
        {KEY_A,OSK_BTN_CROSS},{KEY_B,OSK_BTN_CIRCLE},{KEY_X,OSK_BTN_TRIANGLE},
        {KEY_Y,OSK_BTN_SQUARE},{KEY_L,OSK_BTN_L},{KEY_R,OSK_BTN_R},
        {KEY_ZR,OSK_BTN_EXT_R2},{KEY_SELECT,OSK_BTN_SELECT},{KEY_START,OSK_BTN_START},
        {KEY_DUP,OSK_BTN_UP},{KEY_DDOWN,OSK_BTN_DOWN},
        {KEY_DLEFT,OSK_BTN_LEFT},{KEY_DRIGHT,OSK_BTN_RIGHT}
    };
    OskInput in={0};
    for (unsigned i=0;i<sizeof map/sizeof *map;i++) {
        if (held&map[i].key) in.buttons|=map[i].button;
        if (down&map[i].key) in.pressed|=map[i].button;
    }
    stick56(move,&in.lx,&in.ly);
    stick56(look,&in.rx,&in.ry);
    return in;
}

static u64 previous139;
#include "frame_trace.h"
#include "panel83.h"
#include "touch86.h"
/* Reserve enough for a full world state before play starts; loading a long
 * game must not depend on finding a larger heap block later. */
#define SAVES93_IMAGE_CAP (1u<<20)
#define SAVES93_PERSIST_SETTINGS 1
#define SAVES93_NEWGAME_CAPTURE 0
#include "saves93.h"
static void ctr93_sync_settings(void);
static bool ctr93_persist_cfg;
#include "movie84.h"
#include "title123.h"
#include "dialogue93.h"
#include "frontend93.h"
static int ctr93_vol10(f32 v) {
    int n=(int)(v*10.f+0.5f);
    return n<0?0:n>10?10:n;
}
static void ctr93_sync_settings(void) {
    const OskUiSettings *st=osk_ui_settings();
    if (!st) return;
    fe93.cfg.invert=st->invert_y?1:0;
    fe93.cfg.subtitles=!!st->subtitles_general;
    fe93.cfg.difficulty=st->difficulty;
    fe93.cfg.master=ctr93_vol10(st->master_volume);
    fe93.cfg.music=ctr93_vol10(st->music_volume);
    fe93.cfg.effects=ctr93_vol10(st->effects_volume);
    fe93.cfg.voice=ctr93_vol10(st->voice_volume);
    int look=(int)(st->look*150.f+25.f+0.5f);
    fe93.cfg.look_pct=look<25?25:look>175?175:look;
    fe93_clamp(&fe93.cfg);
    if (ctr93_persist_cfg) fe93_save_settings(&fe93.cfg);
    saves93.settings_dirty=1;
}
#include "combat93.h"
#include "hooks_test93.h"
#include "requests_test93.h"
#include "requests_extra_test93.h"
#include "ui/ui_loading.h"
static void loading_frame93(OskInput input,bool waiting) {
    if (!waiting && !loading93) return;
    OskUiContext ctx={.quests=osk_quest_app_sys(),.skills=osk_app_player_skills()};
    if (!waiting) {
        C3D_FrameSync();
        osk_ui_loading_tick(OSK_UI_LOAD_NONE,&input,&ctx,1.f/30);
        osk_ui_model_shutdown();
        loading93=false;
        return;
    }
    if (!stream84) stream84=linearAlloc(sizeof *stream84);
    if (!stream84) return;
    bool first=!loading93;
    loading93=true;
    static unsigned samples;
    static bool captured;
    static float orientation[3];
    if (first) samples=0;
    if (probe93_active && !captured && samples>=4) {
        circlePosition turn={.dx=120};
        stick56(turn,&input.rx,&input.ry);
    }
    begin84();
    osk_ui_loading_tick(OSK_UI_LOAD_ON,&input,&ctx,1.f/30);
    osk_ui_model_tick(&input,&scene->view,1.f/30);
    triangles86=mapped86=0;
    if (osk_ui_model_draws(&camera86,&objects86)) preview86();
    end84();
    static bool ready;
    if (first || ready!=(triangles86!=0)) {
        ready=triangles86!=0;
        background88(JOURNAL83);
        char level[64];
        snprintf(level,sizeof level,L93(loading_level),ctx.skills?(unsigned)ctx.skills->level:1);
        label83(0,8,320,gold83,level,true);
        rule83(31);
        wrap83(osk_ui_loading_tip(),45,9);
        rule83(211);
        if (ready) label83(0,218,320,gold83,L93(rotate),true);
        show83(NULL);
        OSK_LOGI("CTR93 LSCR triangles %u textured %u",triangles86,mapped86);
    }
    if (probe93_active && !captured && triangles86 && mapped86 && objects86->count &&
        objects86->items[0].world) {
        const float *r=objects86->items[0].world;
        if (++samples==4) {
            memcpy(orientation,r,sizeof orientation);
            show83("sdmc:/loading93.raw");
            if (!land_capture("sdmc:/load93a.bgr")) samples=0;
        } else if (samples>=16) {
            float delta=0;
            for (int i=0;i<3;i++) delta+=fabsf(orientation[i]-r[i]);
            if (delta>.001f && land_capture("sdmc:/load93b.bgr")) {
                captured=true;
                OSK_LOGI("CTR93 LSCR turn %.4f frames %u triangles %u mapped %u",
                         delta,samples,triangles86,mapped86);
            }
        }
    }
}
/* Keep LSCR interactive while the streamer catches up. Run the same view
 * selection as land_draw without submitting or advancing the simulation. */
static struct {
    u64 start;
    unsigned passes,stable,parts,skins,uploads0,next157,total157;
} warm96;
static bool intro_preload96;
static bool preload96(const OskAppFrame *f) {
    if (!warm96.passes) {
        warm96.start=svcGetSystemTick();
        warm96.uploads0=uploads;
    }
    ++warm96.passes;
    acquired=false;
    ++epoch;
    reads=0;
    map_read_limit=24;
    float ty=tanf(f->view.fov_y*.5f),tx=ty*C3D_AspectRatioTop;
    clip_view(&f->view,tx,ty);
    Preload96 stats={0};
    unsigned land=0,missing=dyn_missing,land_missing=0;
    dyn_prepare(f,tx,ty);
    unsigned dyn_misses=dyn_missing-missing;
    dyn_missing=missing;
    prepare_models(f,ty,&stats,collect111(f,tx,ty));
    for (unsigned i=0;i<f->draws.count && land<LAND_QUADS;i++) {
        const OskDrawItem *d=f->draws.items+i;
        if (d->pass!=OSK_PASS_TERRAIN || !d->mesh || d->submesh>=4) continue;
        const OskTerrainHeader *h=(const void *)(uintptr_t)d->mesh;
        if (h->magic!=OSK_TERRAIN_MAGIC || h->vertex_format!=OSK_VF_TERRAIN ||
            h->index_count!=LAND_NI || !land_visible96(h,d->submesh)) continue;
        land++;
        if (baked_ready && land_slot(h->grid_x,h->grid_y,d->submesh)>=0) continue;
        land_missing+=!land_diffuse96(h->quad+d->submesh);
    }
    map_read_limit=10;
    const OskResStats *r=osk_res_stats();
    unsigned ms=(unsigned)((svcGetSystemTick()-warm96.start)*1000/SYSCLOCK_ARM11);
    /* The opening ride must not start a fast frame loop while its actors are
       still absent: fixed-step simulation would outrun the real-time streamer. */
    bool actors_ready=f->interior || !intro_preload96 || dyn_skin_count;
    const OskWorldStats *ws=osk_world_stats();
    bool stable=stats.parts && actors_ready && stats.parts==warm96.parts &&
        dyn_skin_count==warm96.skins && !reads && !r->in_flight;
    if (f->interior) {
        /* Background requests elsewhere in the dungeon need not hold up
           arrival. Require two quiet passes with nearby shells and visible
           indexed surfaces ready. Don't let a single slow SD pass end it. */
        stable=stats.parts && stats.parts==warm96.parts && !ws->room_waiting &&
               !stats.unloaded && !reads && !ws->draws_overflow;
        if (warm96.passes==1)
            OSK_LOGI("CTR117 first %08lx missing structure %u maps %u queued %u flight %u",
                     (unsigned long)f->location_form,(unsigned)ws->room_waiting,stats.unloaded,
                     (unsigned)r->pending,(unsigned)r->in_flight);
    }
    warm96.stable=stable?warm96.stable+1:0;
    warm96.parts=stats.parts;
    warm96.skins=dyn_skin_count;
    bool ready=warm96.stable>=2 && (!r->pending || (r->budget_stalls && warm96.stable>=5));
    if (f->interior) {
        ready=warm96.stable>=2 && (!ws->refs_pending || warm96.stable>=6);
        if (!ready && ms<12000 && warm96.passes<180) {
            if (!stats.unloaded && !ws->room_waiting) warm_room_maps117(2);
            return false;
        }
        OSK_LOGI("CTR117 arrival %08lx %s passes %u missing structure %u maps %u pending %u overflow %u",
                 (unsigned long)f->location_form,ready?"ready":"limit",warm96.passes,
                 (unsigned)ws->room_waiting,stats.unloaded,(unsigned)ws->refs_pending,(unsigned)ws->draws_overflow);
    } else if (!ready && ms<5000 && warm96.passes<120) {
        /* Don't extend the readiness criteria or compete with visible reads. */
        if (residency121 && reads<24 && !stats.unloaded && !dyn_misses && !land_missing &&
            ms<4000 && !gpu_probe107) {
            map_read_limit=24;
            warm_outside157(f,&warm96.next157,&warm96.total157);
            map_read_limit=10;
        }
        return false;
    }
    OSK_LOGI("CTR96 preload %s %u ms passes %u land %u parts %u skins %u uploads %u pending %u flight %u free %u KiB",
             ready?"settled":"limit",ms,warm96.passes,land,stats.parts,dyn_skin_count,uploads-warm96.uploads0,
             (unsigned)r->pending,(unsigned)r->in_flight,(unsigned)linearSpaceFree()/1024);
    OSK_LOGI("CTR96 preload missing static unindexed %u unloaded %u dynamic %u land %u",
             stats.unindexed,stats.unloaded,dyn_misses,land_missing);
    memset(&warm96,0,sizeof warm96);
    return true;
}
/* Sample at tick boundaries. VBlank buckets describe elapsed display
   intervals, not a blocking wait or a count of unique presented images. */
static u32 vblank140;
static struct {
    u64 wall,pace,requested,queue;
    unsigned n,slept,pending,polls,vb[5],slow;
} timing140;
static void record140(u64 elapsed,u32 vb,u64 pace,u64 queue,unsigned polls,bool pending) {
    timing140.wall+=elapsed;
    timing140.pace+=pace;
    timing140.requested+=pace_requested;
    timing140.queue+=queue;
    timing140.slept+=pace_requested!=0;
    timing140.polls+=polls;
    timing140.pending+=pending;
    timing140.vb[vb<4?vb:4]++;
    timing140.slow+=elapsed>SYSCLOCK_ARM11/25;
    if (++timing140.n<100) return;
    double ms=10./SYSCLOCK_ARM11;
    if (fg151.attempts) {
        static unsigned prevGen,prevAck,prevExtra,prevLost;
        unsigned real=lcd151.acks,extra=lcd151.extras,lost=lcd151.replaced;
        OSK_LOGI("CTR151 window enabled %u generated %u real_ack %u extra_ack %u replaced %u",
                 fg151.enabled,fg151.generated-prevGen,real-prevAck,extra-prevExtra,lost-prevLost);
        prevGen=fg151.generated; prevAck=real; prevExtra=extra; prevLost=lost;
    }
    if (geometry149 || kick150) {
        static unsigned prev_jobs,prev_kicks;
        static u64 prev_overlap,prev_join,prev_blocked,prev_lead;
        unsigned jobs=stat149.jobs-prev_jobs,kicks=kick_frames-prev_kicks;
        OSK_LOGI("CTR150 jobs %u overlap %.3f join %.3f blocked %.3f kicks %u lead %.3f",
            jobs,(stat149.overlap-prev_overlap)*ms,(stat149.join-prev_join)*ms,
            (stat149.blocked-prev_blocked)*ms,kicks,(kick_ticks-prev_lead)*ms);
        prev_jobs=stat149.jobs; prev_kicks=kick_frames;
        prev_overlap=stat149.overlap; prev_join=stat149.join;
        prev_blocked=stat149.blocked; prev_lead=kick_ticks;
    }
    OSK_LOGI("CTR140 cap %u fps %.2f pace %.3f requested %.3f slept %u queue %.3f polls %u pending %u vb %u/%u/%u/%u/%u over40 %u",
             !(unlocked139 || walk_unlocked96),100.*SYSCLOCK_ARM11/timing140.wall,
             timing140.pace*ms,timing140.requested*ms,timing140.slept,timing140.queue*ms,
             timing140.polls,timing140.pending,timing140.vb[0],timing140.vb[1],
             timing140.vb[2],timing140.vb[3],timing140.vb[4],timing140.slow);
    memset(&timing140,0,sizeof timing140);
}
static unsigned sequence144;
App174 app174;
static void report144(void) {
    const App174 *a=&app174;
    OSK_LOGI("CTR174 frame %u input %u blessings %u clocks %u marks %u stream %u ragBodies %u ragSteps %u ragTime %u ragPose %u",
        sequence144,a->input,a->blessings,a->clocks,a->marks,a->stream,a->ragBodies,a->ragSteps,a->ragTime,a->ragPose);
    OSK_LOGI("CTR174 frame %u init %u player %u env %u res %u world %u props %u physics %u draws %u lights %u grass %u actors %u items %u combat %u fx %u audio %u quest %u tail %u",
        sequence144,a->init,a->player,a->env,a->res,a->world,a->props,a->physics,a->draws,a->lights,
        a->grass,a->actors,a->items,a->combat,a->fx,a->audio,a->quest,a->tail);
    OSK_LOGI("CTR174 frame %u context %u update %u scenes %u starts %u ai %u scripts %u cells %u nearby %u scan %u packages %u vehicles %u triggers %u events %u",
        sequence144,a->context,a->update,a->parts[0],a->parts[1],a->parts[2],a->parts[3],
        a->cells,a->nearby,a->scan,a->packages,a->vehicles,a->triggers,a->events);
    /* One row per sampled gameplay frame, converted to us. Vertex work
       nests inside the packet loop; texture lookup nests inside selection. */
    unsigned us[COUNT144];
    for (unsigned i=0;i<COUNT144;i++) us[i]=trace_us(ticks144[i]);
    OSK_LOGI("CTR144 frame %u room %u batches %u scan %u rank %u join %u select %u maps %u sort %u cache %u vertices %u packets %u flush %u",
        sequence144,(unsigned)scene->interior,batches144,us[SCAN144],us[RANK144],us[JOIN144],
        us[SELECT144]-us[LOOKUP144],us[LOOKUP144],us[SORT144],us[CACHE144],us[VERT144],
        us[INDEX144]-us[VERT144],us[FLUSH144]);
    OSK_LOGI("CTR144 frame %u static %u skinwait %u dynamic %u end %u queue %u active %u visible %u animated %u",
        sequence144,us[STATIC144],us[SKINWAIT144],us[DYNAMIC144],us[END144],us[QUEUE144],
        actor144.active,actor144.visible,actor144.animated);
    OSK_LOGI("CTR144 frame %u setup %u face %u behavior %u motion %u gaze %u lod %u separate %u animation %u finish %u draws %u",
        sequence144,(unsigned)actor144.setup,(unsigned)actor144.face,(unsigned)actor144.behavior,
        (unsigned)actor144.motion,(unsigned)actor144.gaze,(unsigned)actor144.lod,(unsigned)actor144.separate,
        (unsigned)actor144.animation,(unsigned)actor144.finish,(unsigned)actor144.draws);
}
static bool play_tick(OskInput input) {
    sample144=profile144 && (++sequence144%7==0) && !loading93 && !warm96.passes;
    if (sample144) {
        memset(&actor144,0,sizeof actor144);
        memset(&app174,0,sizeof app174);
        memset(ticks144,0,sizeof ticks144);
        batches144=0;
    }
    u64 begin=svcGetSystemTick();
    u32 vb=C3D_FrameCounter(0),polls=polls141;
    u64 elapsed=begin-previous139;
    bool continuous=previous139 && elapsed && elapsed<SYSCLOCK_ARM11/2 && !loading93 && !warm96.passes;
    float step=1.f/30;
    if (unlocked139 && continuous) step=fminf(step,(float)elapsed/SYSCLOCK_ARM11);
    u64 wait=wait_ticks,model_start=profile.model,models=0;
    unsigned loaded=uploads,wraps=wrap_waits;
    osk_prof_frame_begin();
    if (warm96.passes) scene=osk_app_frame(&(OskInput){0},0.f);
    else {
        dialogue93_before_app_frame(&input,step);
        scene=osk_app_frame(&input,step);
    }
    u64 app=svcGetSystemTick();
    osk_prof_frame_end();
    if (!scene) return false;
    bool drawn=scene->transition==OSK_APP_TRANSITION_NONE && !osk_app_ground_pending();
    /* A script or fast travel can move the player within the same large
       interior without going through the load-door state machine. */
    static float previous117[3];
    static u32 room117;
    bool jump117=false;
    if (drawn && scene->interior && room117 && room117==scene->location_form) {
        float distance2=0;
        for (int k=0;k<3;k++) {
            float delta=scene->player_pos[k]-previous117[k];
            distance2+=delta*delta;
        }
        jump117=distance2>2048.f*2048.f;
        if (jump117) OSK_LOGI("CTR117 interior jump %08lx",(unsigned long)room117);
    }
    room117=drawn && scene->interior ? scene->location_form : 0;
    if (room117) memcpy(previous117,scene->player_pos,sizeof previous117);
    if (!drawn) { cancel151(); memset(&warm96,0,sizeof warm96); }
    else if (loading93 || !screen.submitted || warm96.passes || jump117) {
        sample144=0;
        drawn=preload96(scene);
    }
    loading_frame93(input,!drawn);
    u64 draw=svcGetSystemTick(),render=draw;
    if (drawn) {
        fg151.sampled=begin;
        fg151.enabled=(probe151?!probeOff151:fe93.cfg.fg) && continuous && !title123.active &&
                      !osk_app_is_paused() && !jump117;
        if (!land_draw(scene)) return false;
        static unsigned last_trim;
        if (linearSpaceFree()<2u*1024*1024 && screen.submitted-last_trim>60) {
            C3D_FrameSync();
            unsigned dropped=osk_res_drop_cached();
            last_trim=screen.submitted;
            if (dropped) OSK_LOGI("CTR93 memory trim %u free %u KiB",dropped,(unsigned)linearSpaceFree()/1024);
        }
        render=svcGetSystemTick();
        models=profile.model-model_start;
        profile.app+=draw-begin;
        profile.render+=render-draw;
        static const char *zones[]={"game","world","actors","quest","combat","residency","stream"};
        static float totals[7],peak;
        for (unsigned i=0;i<7;i++) totals[i]+=osk_prof_zone_last_ms(zones[i]);
        peak=fmaxf(peak,osk_prof_last_cpu_ms());
        if (++profile.n==100) {
            OSK_LOGI("CTR91 simulation game %.2f world %.2f actors %.2f quest %.2f combat %.2f residency %.2f stream %.2f peak %.2f ms",
                     totals[0]/100,totals[1]/100,totals[2]/100,totals[3]/100,totals[4]/100,totals[5]/100,totals[6]/100,peak);
            memset(totals,0,sizeof totals);
            peak=0;
            double ms=10./SYSCLOCK_ARM11;
            OSK_LOGI("CTR93 dynamic ms prep %.2f skin %.2f fx %.2f flush %.2f | per frame player parts %.1f other parts %.1f skin verts %u fx verts %u sprites %.1f draws %.1f | scaled total %u",
                     dyn_cost93.prepare*ms,dyn_cost93.skin*ms,dyn_cost93.effects*ms,dyn_cost93.flush*ms,
                     dyn_cost93.player*.01,dyn_cost93.others*.01,dyn_cost93.skin_v/100,dyn_cost93.fx_v/100,
                     dyn_cost93.sprites*.01,dyn_cost93.draws*.01,scaled_frames);
            OSK_LOGI("CTR105 skin stage %.2f submit %.2f frame wait %.2f ms",
                     dyn_cost93.stage*ms,(dyn_cost93.skin-dyn_cost93.stage)*ms,dyn_cost93.wait*ms);
            memset(&dyn_cost93,0,sizeof dyn_cost93);
            OSK_LOGI("CTR91 profile interior %u app %.2f render %.2f models %.2f npc %.2f GPU %.2f ms",
                     (unsigned)scene->interior,profile.app*ms,profile.render*ms,profile.model*ms,profile.npc*ms,profile.gpu/100);
            memset(&profile,0,sizeof profile);
        }
    }
    u64 pace=svcGetSystemTick();
    if (unlocked139 && drawn) pace_requested=0;
    else pace_30();
    u64 end139=svcGetSystemTick();
    trace_frame(begin,app,draw,render,pace,models,wait,loaded,wraps,drawn);
    if (continuous && drawn)
        record140(elapsed,vb-vblank140,end139-pace,wait_ticks-wait,polls141-polls,gspIsPresentPending(GFX_TOP));
    previous139=drawn?begin:0;
    vblank140=vb;
    if (sample144 && drawn) report144();
    if (ctr_profile147) ctr_report147();
    sample144=0;
    return true;
}

// Replay only: draw the unchanged scene once more on the arms frame so the
// model/LAND caches see an exact repeat (same camera, skin and equipment).
// The submission is real, so it gets its own trace row; scaled/GPU counts and
// the per-tick trace schema stay one-to-one. The 100-frame profiling window
// remains only over simulated ticks.
static bool play_frozen93(void) {
    u64 begin=svcGetSystemTick();
    u64 wait=wait_ticks,model_start=profile.model;
    unsigned loaded=uploads,wraps=wrap_waits;
    bool drawn=scene->transition==OSK_APP_TRANSITION_NONE && !osk_app_ground_pending();
    if (!drawn) return false;
    typeof(profile) saved=profile;
    if (!land_draw(scene)) return false;
    u64 render=svcGetSystemTick();
    u64 models=profile.model-model_start;
    profile=saved;
    u64 pace=render;
    pace_30();
    trace_frame(begin,begin,begin,render,pace,models,wait,loaded,wraps,drawn);
    return true;
}

/* Compare model-space bones, not screen pixels or actor translation: walking
   the camera up to a rigid NPC must not register as an animation. */
static bool npc93_sample(void) {
    static float previous[128][12];
    static unsigned count, samples, changed, peak;
    OskActorInfo info;
    for (unsigned i=0;i<256;i++) {
        if (!osk_actors_debug_info(i,&info) || info.ref_id!=LUCAN ||
            !info.model || !info.meshes_ready || !info.bone_count) continue;
        unsigned n=info.bone_count>128 ? 128 : info.bone_count;
        unsigned moved=0;
        if (count==n) for (unsigned b=0;b<n;b++) {
            for (unsigned k=0;k<12;k++) {
                if (fabsf(previous[b][k]-info.model[12*b+k])>.001f) {
                    moved++;
                    break;
                }
            }
        }
        count=n;
        memcpy(previous,info.model,n*sizeof previous[0]);
        if (moved>peak) peak=moved;
        if (moved>=2) changed++;
        if (++samples==1 && !land_capture("sdmc:/npc93a.bgr")) return false;
        if (changed==10 && moved>=2) {
            OSK_LOGI("CTR93 Lucan pose samples %u changed %u peak bones %u/%u meshes %u unmapped %u",
                     samples,changed,peak,n,(unsigned)info.meshes_ready,(unsigned)info.skin_unmapped);
            return land_capture("sdmc:/npc93b.bgr");
        }
        break;
    }
    return true;
}

static void answer_probe93(void *user,int choice) { *(int *)user=choice; }
static void pause_probe_input93(unsigned tick,Fe93Input *in) {
    if (!tick) *in=fe93_touch_f(231,150,true);
    if (tick==2) *in=fe93_touch_f(245,165,true);
    if (tick>=4) {
        show83("sdmc:/pause-settings93.raw");
        in->down=KEY_B;
    }
}
static bool pause_probe93(void) {
    Fe93Settings old=fe93.cfg,disk={0};
    osk_app_pause(1);
    fe93_script_hook=pause_probe_input93;
    fe93_pause_settings();
    fe93_script_hook=NULL;
    bool ok=osk_app_is_paused() && fe93_load_settings(&disk) &&
            disk.fps!=old.fps && fps93_enabled==disk.fps && disk.look_pct==100 &&
            fabsf(osk_ui_settings()->look-.5f)<.001f;
    OSK_LOGI("CTR93 pause settings %s look %d FPS %d -> %d",ok?"PASS":"FAIL",disk.look_pct,old.fps,disk.fps);
    fe93.cfg=old;
    fe93_apply_runtime();
    ctr93_sync_settings();
    osk_app_pause(0);
    return ok;
}
static bool map_probe93(void) {
    tab83=MAP83;
    osk_app_pause(1);
    if (!req93_wait_movie(120)) return false;
    OskUiMapView before,after;
    if (!map_count93 || !osk_ui_map_view(&before) || !land_capture("sdmc:/map93.bgr")) return false;
    for (int i=0;i<14;i++) {
        u32 held=KEY_TOUCH,down=i?0:KEY_TOUCH;
        touch86((touchPosition){.px=220-i*9,.py=119},&held,&down);
        circlePosition turn={.dx=76,.dy=50};
        menu84(held,down,&turn);
        pace_30();
    }
    if (!osk_ui_map_view(&after) || !land_capture("sdmc:/map93-turn.bgr")) return false;
    float dist=hypotf(after.eye[0]-before.eye[0],after.eye[1]-before.eye[1]);
    if (dist<20000 || fabsf(after.yaw-before.yaw)<.1f || fabsf(after.pitch-before.pitch)<.05f) return false;
    OSK_LOGI("CTR93 map PASS pan %.0f yaw %.3f pitch %.3f",dist,after.yaw-before.yaw,after.pitch-before.pitch);
    menu84(KEY_B,KEY_B,NULL);
    return extra93_closed(45) && !map_mesh93;
}
static bool quick_probe93(void) {
    static OskUiContext ctx;
    saves93_ui_context(&ctx,scene);
    saves93_frame(&ctx,scene,1.f/30,0);
    osk_app_saves_quick();
    const float hour=scene->hour;
    for (int i=0;i<600 && aptMainLoop();i++) {
        saves93_frame(&ctx,scene,1.f/30,0);
        if (!saves93_io_busy() && osk_save_io_latest()==OSK_SAVE_SLOT_QUICK) break;
        gspWaitForVBlank();
    }
    if (osk_save_io_latest()!=OSK_SAVE_SLOT_QUICK) return false;
    osk_app_set_time(hour>12?4:20);
    if (!play_tick((OskInput){0}) || fabsf(scene->hour-hour)<1) return false;
    const float changed=scene->hour;
    if (!saves93_start_load(OSK_SAVE_SLOT_QUICK)) return false;
    int loaded=0;
    for (int i=0;i<600 && !loaded && aptMainLoop();i++) {
        loaded=saves93_handle_io();
        gspWaitForVBlank();
    }
    if (loaded!=1 || !play_tick((OskInput){0}) || fabsf(scene->hour-hour)>.2f) return false;
    OSK_LOGI("CTR93 quick load PASS %.3f -> %.3f -> %.3f",hour,changed,scene->hour);
    return true;
}
static bool dialogue_probe93;
static bool talk_probe93(void) {
    osk_app_teleport((float[]){21965,-45656,-118},2.35619f);
    if (!idle(10) || !prompt93 || !scene->door_target || !land_capture("sdmc:/door93.bgr")) return false;
    OSK_LOGI("CTR93 crosshair door %08lx %s",(unsigned long)scene->door_target,prompt93->last);
    if (!door(0x1341f,SHOP)) return false;
    for (int i=0;i<900 && osk_quest_get_stage(osk_quest_app_sys(),CLAW_QUEST)<5;i++)
        if (!play_tick((OskInput){0})) return false;
    OskActorState a;
    if (!osk_actors_get_loaded(LUCAN,&a)) return false;
    osk_app_teleport((float[]){a.pos[0],a.pos[1]-90,a.pos[2]},0);
    if (!idle(5)) return false;
    if (!strncmp(ctr93_action_prompt(),"~!",2)) {
        land_capture("sdmc:/crime93.bgr");
        OSK_LOGI("CTR93 crosshair crime %s",prompt93->last);
    }
    for (int i=0;i<=12;i++) {
        const char *name=osk_quest_ref_name(osk_quest_app_sys(),LUCAN);
        const char *target=ctr93_action_prompt();
        OSK_LOGI("CTR93 aim %d %s target %s",i,name?name:"-",target);
        if (name && *name && *target=='~' && strstr(target,name) && !strcmp(target,prompt93->last)) {
            if (!land_capture("sdmc:/actor93.bgr")) return false;
            OSK_LOGI("CTR93 crosshair actor %s",target);
            if (!play_tick(pad56(KEY_A,KEY_A,(circlePosition){0},(circlePosition){0}))) return false;
            break;
        }
        if (i==12 || !osk_actors_get_loaded(LUCAN,&a)) return false;
        float yaw=(i+1)*.52359878f;
        osk_app_teleport((float[]){a.pos[0]-55*sinf(yaw),a.pos[1]-55*cosf(yaw),a.pos[2]},yaw);
        if (!idle(2)) return false;
        osk_app_test_aim((float[]){a.pos[0],a.pos[1],a.pos[2]+118});
        if (!idle(8)) return false;
    }
    bool skipped=false;
    for (unsigned i=0;i<240 && aptMainLoop();i++) {
        if (!play_tick((OskInput){0})) return false;
        const OskDialogueView *d=osk_dialogue_view();
        if (!d || !d->active) return false;
        if (i%24!=23 || !dlg93_overlay) continue;
        home83(d);
        if (d->speaking) {
            show83("sdmc:/line93.raw");
            if (!land_capture("sdmc:/line93.bgr")) return false;
            talk_touch93((touchPosition){.px=210,.py=215});
            skipped=true;
        } else if (d->nchoices) {
            show83("sdmc:/talk93.raw");
            if (!land_capture("sdmc:/talk93.bgr")) return false;
            u32 before=d->turn;
            talk_touch93((touchPosition){.px=100,.py=TALK_Y93+14});
            if (osk_dialogue_view()->turn==before) return false;
            OSK_LOGI("CTR93 dialogue touch PASS skip %d turn %lu -> %lu",skipped,
                     (unsigned long)before,(unsigned long)osk_dialogue_view()->turn);
            return true;
        }
    }
    return false;
}
#include "chargen93.h"
#include "intro95_ctr.h"
#include "skills95_probe.h"
#include "browser188_probe.h"
/* ExitOnly: render two known directions over the real Riverwood bottom HUD.
 * The quest cache and save are untouched. */
static bool radar_probe109(void) {
    home83(NULL);
    OskQuestTarget t[2]={0};
    t[0].world=scene->map_world;
    t[0].in_player_space=1;
    t[0].pos[0]=scene->map_pos[0]+4*units88;
    t[0].pos[1]=scene->map_pos[1];
    t[1].nway=1;
    t[1].way[0].world=scene->map_world;
    t[1].way[0].door=1;
    t[1].way[0].pos[0]=scene->map_pos[0]-80*units88;
    t[1].way[0].pos[1]=scene->map_pos[1];
    u64 start=svcGetSystemTick();
    for (unsigned i=0;i<100;i++) draw_targets88(t,2);
    u64 ticks=svcGetSystemTick()-start;
    bool ok=page83[176*240+134]==rgb83(gold83) && page83[113*240+134]==rgb83(ink83)
            && page83[116*240+134]==rgb83(gold83);
    OSK_LOGI("CTR109 radar fixture %d two pins %.2f us",ok,ticks*(10000.0/SYSCLOCK_ARM11));
    show83("sdmc:/radar109.raw");
    return ok;
}
static bool helgen_probe95,cart_probe96;
static bool dungeon117;
#include "csnd96.h"
static bool solitude96,city_sound96,city_cold96,city_walk96;
static bool meadow138;
static bool decals143;
static const float probePos143[][3]={{11331,-72756,5824},{20094,-79246,8504}};
static const float meadowPos138[][3]={{-119808,-27648,1200},{-52224,-56320,1272}};
static float walk_turn96,walk_x96,walk_y96;
static int walk_cmp96(const void *a,const void *b) {
    u32 x=*(const u32*)a,y=*(const u32*)b;
    return (x>y)-(x<y);
}
static bool walk_sample96(unsigned n,const OskAppFrame *f) {
    static u32 us[300],slow,skins;
    static unsigned poses,lod_skips,hidden,anim_us;
    static unsigned visible,peak_visible;
    static u64 prev,total;
    static float x,y,distance;
    u64 now=svcGetSystemTick();
    if (n<60) return true;
    if (n==60) walk_fx_ticks96=0;
    if (n>60) {
        u32 dt=(now-prev)*1000000ULL/SYSCLOCK_ARM11;
        us[n-61]=dt;
        total+=dt;
        slow+=dt>40000;
        skins+=dyn_skin_count;
        const OskActorStats *actors=osk_actors_stats();
        if (actors) {
            visible+=actors->visible;
            if (actors->visible>peak_visible) peak_visible=actors->visible;
            poses+=actors->animated;
            lod_skips+=actors->skipped_lod;
            hidden+=actors->skipped_offscreen;
            anim_us+=actors->anim_us;
        }
        distance+=hypotf(f->player_pos[0]-x,f->player_pos[1]-y);
    }
    x=f->player_pos[0]; y=f->player_pos[1];
    if ((n-60)%100==0) {
        const OskActorStats *stats=osk_actors_stats();
        if (n==60) {
            OskActorState nearby[64];
            unsigned count=osk_actors_list(nearby,64);
            unsigned bins[12]={0};
            for (unsigned i=0;i<count;i++) {
                float dx=nearby[i].pos[0]-x,dy=nearby[i].pos[1]-y;
                if (dx*dx+dy*dy>2500.f*2500.f) continue;
                float angle=atan2f(dx,dy)-f->map_heading;
                int sector=(int)roundf(angle*(6.f/3.14159265f));
                bins[(sector%12+12)%12]++;
            }
            OSK_LOGI("CTR96 walk nearby per 30 degrees clockwise from camera %u %u %u %u %u %u %u %u %u %u %u %u",
                     bins[0],bins[1],bins[2],bins[3],bins[4],bins[5],bins[6],bins[7],bins[8],bins[9],bins[10],bins[11]);
        }
        OSK_LOGI("CTR96 walk %u pos %.0f %.0f parts %u skins %u visible %u omitted %u",n,x,y,
                 screen.last_parts,dyn_skin_count,stats?(unsigned)stats->visible:0,skin_omitted96);
        char path[48];
        snprintf(path,sizeof path,"sdmc:/walk96-%u.bgr",n);
        if (!screen.last_parts || !land_capture(path)) return false;
        now=svcGetSystemTick();
    }
    prev=now;
    if (n==360) {
        qsort(us,300,sizeof *us,walk_cmp96);
        OSK_LOGI("CTR96 walk unlocked %d maestro %d",walk_unlocked96,maestro96);
        if (walk_unlocked96) OSK_LOGI("CTR96 walk FX %.4f ms",walk_fx_ticks96*1000./SYSCLOCK_ARM11/300.);
        OSK_LOGI("CTR96 walk visible %.2f peak %u",visible/300.,peak_visible);
        OSK_LOGI("CTR96 walk poses %u skipped lod %u offscreen %u animation %.3f ms/frame",
                 poses,lod_skips,hidden,anim_us/300000.);
        OSK_LOGI("CTR96 walk distance %.1f skins %.1f fps %.2f median %.2f p95 %.2f max %.2f ms over40 %lu/300",
                 distance,skins/300.,300000000./total,us[149]/1000.,us[284]/1000.,us[299]/1000.,(unsigned long)slow);
        return distance>300 && skins>0;
    }
    return true;
}
enum { SOLITUDE96=0x37edf };
/* Same street markers as river.c, twelve units above the walking surface. */
static const float city96[][4]={
    {-64699,104527,-8397,1.14f},
    {-61192,109273,-7924,-2.30f},
    {-55012,105605,-8692,2.60f}
};
#include "gpu107.h"
static void play56(bool replay,bool exit_only,bool intro95) {
    wheel_held188=false;
    wheel_step188=wheel188=0;
    intro_preload96=intro95;
    unsigned cart95=0;
    bool edited95=false;
    probe93_active=replay && !exit_only && !solitude96;
    unsigned city_view=city_cold96?2:0,city_frame=0;
    walk_y96=.58f*cosf(walk_turn96)-.23f*sinf(walk_turn96);
    walk_x96=-.23f*cosf(walk_turn96)-.58f*sinf(walk_turn96);
    u64 city_start=0;
    unsigned stage=0,t=0,frames=0;
    unsigned prev_uploads=0,prev_mapped=0;
    u64 start=0;
    u64 window=0;
    unsigned first_frame=0;
    unsigned firstAck152=0;
    bool measured152=false;
    float recent_fps=0;
    float origin[3]={0};
    bool talking=false,inside=false;
    printf("%s",solitude96?"Loading Solitude...\n":intro95?"Loading MQ101...\n":"Loading Riverwood...\n");
    osk_log_set_async(1);
    setup84();
    ctr93_persist_cfg=true;
    /* Only automated runs need a sandbox. New Game and Continue share slots. */
    if (helgen_probe95) fe93_cfg_path="sdmc:/3ds/OpenSK/settings_intro95.cfg";
    if (replay) fe93_cfg_path="sdmc:/3ds/OpenSK/settings93_replay.cfg";
    fe93_apply_runtime();
    struct stat cfg_st,oss_st;
    const bool cfg_ok=!replay && stat(FE93_CFG_PATH,&cfg_st)==0;
    const bool oss_ok=!helgen_probe95 && !replay && stat("sdmc:/3ds/OpenSK/saves/settings.oss",&oss_st)==0;
    saves93_init(dungeon117?"sdmc:/3ds/OpenSK/dungeon117-probe/":
                 helgen_probe95?"sdmc:/3ds/OpenSK/intro95-saves/":
                 fe93_continue_probe?FE93_PROBE_DIR:replay?"sdmc:/3ds/OpenSK/test93-saves/":NULL);
    saves93_set_played(1);
    /* Older settings.oss has a zero default. The native switch owns migration. */
    osk_ui_settings()->subtitles_general=fe93.cfg.subtitles;
    if (!replay && oss_ok && (!cfg_ok || oss_st.st_mtime >= cfg_st.st_mtime)) {
        /* settings.oss is newer: mirror it into the frontend config. */
        ctr93_sync_settings();
    } else {
        /* The frontend config was changed more recently: re-apply it and
           persist it back into settings.oss on the next frame. */
        fe93_apply_runtime();
        if (!replay) saves93.settings_dirty=1;
    }
    if ((dungeon117 || ((!replay || fe93_continue_probe) && fe93_action()==FE93_ACT_CONTINUE)) &&
        !saves93_continue()) goto finish93;
    osk_ui_box_enable(!replay);
    osk_ui_help_enable(!replay);
    /* Automated routes cannot answer a modal. The isolated exit probe
       exercises the same interactive lock path as normal gameplay. */
    const bool lock_probe125=exit_only && !level_probe95 && !dialogue_probe93 && !fe93_continue_probe;
    osk_app_lock_ui(!replay || lock_probe125);
    OSK_LOGI("CTR125 interactive locks %d",!replay || lock_probe125);
    if (intro95 && !intro95_begin()) { report("MQ101 failed"); goto finish93; }
    title123_start(intro95 && !gpu_probe107);
    loadplates88();
    if (city_sound96 && !cs96_prepare()) { report("CSND setup failed"); goto finish93; }
    bool captured_sub96=false;
    bool measured_cart107=false;
    trace_begin();
    previous139=0;
    memset(&timing140,0,sizeof timing140);
    while (aptMainLoop()) {
        hidScanInput();
        u32 down=hidKeysDown(),held=hidKeysHeld();
        if (start && !replay) {
            static OskUiContext context;
            saves93_ui_context(&context,scene);
            int restored=saves93_frame(&context,scene,1.f/30,0);
            if (saves93_quit_requested()) break;
            if (restored>0) {
                if (tab83 && stream84) { begin84(); close84(); end84(); }
                tab83=0; talking=false; window=0;
                down=held=0;
            }
            if (saves93_pending_load()) { pace_30(); continue; }
            if (!restored && !tab83 && !loading93 && !talking && osk_save_io_latest()>=0)
                saves93_death_tick(0);
        }
        if (!replay && start && !loading93 && !tab83 && osk_app_race_menu_requested()) {
            if (!chargen93_run(helgen_probe95?4:0)) { report("chargen failed"); break; }
            if (helgen_probe95) edited95=true;
            window=0;
            continue;
        }
        if (intro95 || (!replay && fe93_action()==FE93_ACT_CONTINUE)) {
            if (start && !loading93 && !tab83 && osk_app_race_menu()->open) {
                if (!intro95_pick(held,down)) break;
                window=0;
                continue;
            }
            if (helgen_probe95 && !tab83 && (down&KEY_START)) break;
            intro95_keys(&held,&down);
        }
        if (replay && (down&KEY_START)) break;
        if (!replay && start && !loading93 && !tab83 && (down&KEY_START)) {
            cancel151();
            const u32 shoulder=held&(KEY_L|KEY_R);
            bool quick_load=false;
            if (!talking && !osk_ui_active() && !osk_ui_box_active() && !osk_ui_quantity_active() &&
                (shoulder==KEY_L || shoulder==KEY_R)) {
                if (!saves93.save_ok || saves93_io_busy()) {
                    osk_app_message(saves93.save_ok?L93(busy):L93(sd));
                    continue;
                }
                if (shoulder==KEY_L) {
                    osk_app_saves_quick();
                    continue;
                }
                const OskSaveSlotInfo *quick=osk_save_io_slot(OSK_SAVE_SLOT_QUICK);
                if (!quick || !quick->valid) {
                    osk_app_message(L93(no_quick));
                    continue;
                }
                quick_load=true;
            }
            osk_app_pause(1);
            int action=fe93_pause_controls(quick_load);
            osk_app_pause(0);
            if (action==1) break;
            if (action>=2) {
                int slot=(action-2)/2;
                if (action&1) saves93_start_load(slot);
                else saves93_save(slot,&saves93.frame_ctx);
            }
            home83(talking?osk_dialogue_view():NULL); show83(NULL);
            window=0;
            continue;
        }
        bool wheel_changed188=false;
        if (tab83 && !shelf188() && (down&KEY_START)) down=(down&~KEY_START)|KEY_B;
        if (talking || loading93 || osk_ui_box_active()) {
            wheel_held188=false; wheel188=wheel_step188=0;
        }
        if (!replay && talking && !loading93 && !tab83 && !osk_ui_box_active() &&
            (down&KEY_TOUCH) && !(down&(KEY_A|KEY_B|KEY_DUP|KEY_DDOWN))) {
            touchPosition touch;
            hidTouchRead(&touch);
            talk_touch93(touch);
        }
        if (!replay && start && !loading93 && (!talking || osk_ui_box_active())) {
            touchPosition touch={0};
            if (held&KEY_TOUCH) hidTouchRead(&touch);
            int previous=tab83;
            if (!tab83) requests_input93(&held,&down);
            if (osk_ui_box_active()) {
                if (down&KEY_TOUCH) {
                    if (skills95_question()) down|=skills95_answer(touch);
                    else if (touch.py>=184) down|=KEY_A;
                    else down|=touch.py<105?KEY_DUP:KEY_DDOWN;
                }
                menu84(held,previous==tab83?down:0,NULL);
                window=0;
                pace_30();
                continue;
            }
            if (osk_ui_quantity_active()) {
                if (down&KEY_TOUCH) {
                    if (touch.py>=190) down|=touch.px<160?KEY_B:KEY_A;
                    else down|=touch.px<160?KEY_DLEFT:KEY_DRIGHT;
                }
                menu84(held,down,NULL);
                window=0;
                pace_30();
                continue;
            }
            if (tab83==REQUEST93) {
                request_pad93(touch,&held,&down);
                menu84(held,previous==tab83?down:0,NULL);
                window=0;
                pace_30();
                continue;
            }
            bool controls=tab83>=1 && tab83<=MAP83 && osk_ui_active();
            if (controls && tab83==SKILLS83) skills95_pad(touch,&held,&down);
            else if (controls && shelf188()) {
                if ((held&KEY_TOUCH) && !slide188.leaving) touch188(touch,&down);
                else browse188.drag=-1;
            }
            else if (controls) touch86(touch,&held,&down);
            if (down&KEY_ZL) tab83=tab83?0:JOURNAL83;
            if (tab83 && !osk_ui_active()) {
                if (down&KEY_B) tab83=0;
                else if (down&(KEY_DLEFT|KEY_DRIGHT)) tab83=1+(tab83+(down&KEY_DLEFT?3:5))%5;
            }
            if (previous==JOURNAL83 && (down&KEY_TOUCH)) {
                if (touch.py>=215) tab83=0;
            } else if (!tab83 && !previous) {
                if (down&KEY_TOUCH) {
                    if (touch.py>=215) tab83=JOURNAL83;
                    else if (touch.py<=185) wheel_held188=true;
                }
                if (wheel_held188 && (held&KEY_TOUCH)) {
                    int next=direction188(touch);
                    if (next!=wheel188) { wheel188=next; wheel_step188=0; }
                    if (wheel_step188<3) { wheel_step188++; wheel_changed188=true; }
                } else if (wheel_held188) {
                    tab83=wheel188;
                    wheel_held188=false;
                    wheel188=wheel_step188=0;
                }
            }
            if (tab83 || previous) { wheel_held188=false; wheel188=wheel_step188=0; }
            if (tab83) {
                menu84(held,previous==tab83?down:0,NULL);
                window=0;
                pace_30();
                continue;
            }
            if (previous) {
                if (stream84) { begin84(); close84(); end84(); }
                home83(NULL); show83(NULL);
                continue;
            }
        }
        circlePosition move={0},look={0};
        hidCircleRead(&move);
        hidCstickRead(&look);
        if (replay) {
            down=held=0;
            move=look=(circlePosition){0};
            if (stage==1 && t<55) move.dy=156;
            if (stage==1 && t==40) down=held=KEY_Y; /* draw the iron sword: first-person arms */
            /* Finish the draw, then sheathe before the stationary dialogue/cache test. */
            if (stage==2 && t==1) down=held=KEY_Y;
            if ((stage==2 || stage==5) && t==20) down=held=KEY_A;
            if (stage==3 && !talking) {
                if (t%45==0) {
                    OskActorState a;
                    if (!osk_actors_get_loaded(LUCAN,&a)) break;
                    float yaw=(t/45)*1.57079633f;
                    osk_app_teleport((float[]){a.pos[0]-75*sinf(yaw),a.pos[1]-75*cosf(yaw),a.pos[2]},yaw);
                }
                if (t%45==12) down=held=KEY_A;
            }
            if (stage==4 && t%15==0) down=held=KEY_B;
        }
        OskInput input=pad56(held,down,move,look);
        if (city_walk96 && city_frame>=60) {
            /* Counter-rotate the stick to keep crossing the same square. */
            float dir=city_frame<210?1.f:-1.f;
            input.ly=dir*walk_y96;
            input.lx=dir*walk_x96;
        }
        if (loading93) input=(OskInput){.rx=input.rx,.ry=input.ry};
        else {
            /* C-stick camera: 150% is the default in the menu. The vertical
               axis starts lower than the horizontal one, so lift it more. */
            const f32 boost_x=1.4f, boost_y=2.0f;
            input.rx=fmaxf(-1.f,fminf(1.f,input.rx*boost_x));
            input.ry=fmaxf(-1.f,fminf(1.f,input.ry*boost_y));
        }
        /* SELECT is wait in play, charge in inventory. Never send it to free camera. */
        input.buttons&=~OSK_BTN_SELECT;
        input.pressed&=~OSK_BTN_SELECT;
        if (!talking && !loading93) {
            if (held&KEY_DRIGHT) input.buttons|=OSK_BTN_EXT_R2;
            if (down&KEY_DRIGHT) input.pressed|=OSK_BTN_EXT_R2;
        }
        if (replay && stage==14) combat93_input(t,&input);
        if (helgen_probe95) {
            input=(OskInput){0};
            if (cart95>=600 && cart95<660) input.ry=cart95<630?.55f:-.55f;
            if (cart95>=720 && cart95<750) input.rx=cart95<735?.65f:-.65f;
        }
        trace_seat96=cart_probe96 && (cart95==59 || cart95==359);
        if (probe151 && cart_probe96) {
            wide93_requested=frames>=210 && frames<325;
            scale_scene=frames>=270 && frames<350;
            /* Exercise both edges of the runtime switch during one ride. */
            probeOff151=frames>=355 && frames<380;
            if (frames==355 || frames==380)
                OSK_LOGI("CTR151 probe enabled %u generated %u",!probeOff151,fg151.generated);
        }
        if (dungeon117) input=(OskInput){.rx=frames>=90 && frames<175 ? .8f : 0.f};
        if (solitude96 && probe151 && !city_walk96 && !meadow138) {
            fps93_enabled=true;
            if (city_frame==10) osk_app_test_view(1);
            if (city_frame>=20 && city_frame<=60 && !(city_frame%20) && !osk_app_combat_info()->weapon_drawn)
                input.buttons=input.pressed=OSK_BTN_SQUARE;
            if (city_frame>=65 && city_frame<155) input.rx=city_frame<110?.45f:-.45f;
        }
        const bool display_probe106=exit_only && !level_probe95 && !dialogue_probe93 && !fe93_continue_probe;
        if (display_probe106) {
            adaptive93=false;
            wide93_requested=frames>=2 && frames<9;
            scale_scene=frames>=4 && frames<8;
            fps93_enabled=true;
        }
        if (decals143 && city_frame>=60 && city_frame<100)
            input=(OskInput){.rx=city_frame<80?.25f:-.25f};
        if (!play_tick(input)) { report("play frame failed"); break; }
        if (intro95) intro95_trace(scene);
        if (!replay && !tab83 && !loading93 &&
            (osk_ui_box_active() || (osk_ui_active() && osk_ui_screen()!=OSK_UI_NONE))) {
            screens84[REQUEST93]=osk_ui_box_active()?OSK_UI_NONE:osk_ui_screen();
            tab83=REQUEST93;
            osk_app_pause(1);
            window=0;
            pace_30();
            continue;
        }
        if (loading93 || warm96.passes || scene->transition!=OSK_APP_TRANSITION_NONE || osk_app_ground_pending()) {
            window=0;
            continue;
        }
        if (!start) {
            start=osGetTime();
            memcpy(origin,scene->player_pos,sizeof origin);
            report("play ready");
            if (!intro95 && !replay && fe93_was_interactive() && fe93_action()==FE93_ACT_PLAY &&
                osk_app_chargen_available() && !osk_app_race_menu_requested())
                osk_app_request_race_menu(1);
        }
        osk_ui_map_update(scene->player_pos,scene->location_form,scene->interior);
        frames++;
        if (cart_probe96 && (frames==4 || frames==45 || frames==180)) {
            char path[48];
            snprintf(path,sizeof path,"sdmc:/title123-%u.bgr",frames);
            if (!land_capture(path)) break;
        }
        if (dungeon117) {
            if (frames==48 || frames==89 || frames==180 || frames==240) {
                unsigned expected=frames==240?0x371de:0x5de24;
                if (!scene->interior || scene->location_form!=expected || !screen.last_parts) break;
                char path[48];
                snprintf(path,sizeof path,"sdmc:/room117-%u.bgr",frames);
                if (!land_capture(path)) break;
                OSK_LOGI("CTR117 probe %u cell %08x parts %u waiting %u ahead %u budget %u maps %u",
                         frames,expected,screen.last_parts,(unsigned)osk_world_stats()->room_waiting,
                         indoor_ahead117,indoor_budget117,indoor_maps117);
                if (frames==48) osk_app_teleport((float[]){-4538.7f,-19930.6f,-3284.2f},-.0684f);
                if (frames==180 && osk_app_travel(0,0x371de,(float[]){-7329.4f,978.9f,573.1f},1.571f)!=OSK_OK) break;
                if (frames==240) { stage=15; break; }
            }
            continue;
        }
        if (helgen_probe95) {
            float pos[3];
            extern const f32 *ctr_child_world108;
            static unsigned child_frames108;
            if (!gpu_probe107 && ctr_child_world108 && ++child_frames108==8) {
                const OskResStats *stats=osk_res_stats();
                OSK_LOGI("CTR109 child pending %u stalls %u mesh %u KiB spill %u KiB",
                         (unsigned)stats->pending,(unsigned)stats->budget_stalls,
                         (unsigned)(stats->type[OSK_RES_MESH].resident_bytes>>10),(unsigned)(spill_bytes96>>10));
                land_capture("sdmc:/child108.bgr");
            }
            /* The first submitted subtitle may still be in the back buffer. */
            if (!gpu_probe107 && !captured_sub96 && sub96_draws>=5 && osk_dialogue_view() && osk_dialogue_view()->subtitle) {
                if (!land_capture("sdmc:/subtitle96.bgr")) break;
                captured_sub96=true;
            }
            const OskQuestSys *qs=osk_quest_app_sys();
            int mq=osk_quest_get_stage(qs,INTRO95_MQ);
            if (osk_quest_player_vehicle(qs,pos) && !(osk_quest_player_controls(qs)&OSK_QCTL_LOOKING)) {
                cart95++;
                if (cart_probe96 && (cart95==60 || cart95==180 || cart95==360)) {
                    char path[48];
                    snprintf(path,sizeof path,"sdmc:/cart96-%u.bgr",cart95);
                    if (!land_capture(path)) break;
                    OSK_LOGI("CTR96 cart groups %u omitted %u minimum %u/%u",skin_groups96,skin_omitted96,
                             skin_min_v96,skin_min_i96);
                    OSK_LOGI("CTR96 cart %u skins %u verts %u idx %u cumulative texture skips %u capacity %u culled %u free %u KiB",
                             cart95,dyn_skin_count,dyn_skin_nv,dyn_skin_ni,skin_texture96,skin_capacity96,
                             skin_culled96,(unsigned)linearSpaceFree()/1024);
                    if (cart95==360) {
                        if (probe112) {
                            if (!gpu_series107("grid",mq)) break;
                            OSK_LOGI("CTR112 grid PASS");
                        }
                        /* End of isolated replay: no subsequent game tick or save.
                         * Exercise eviction, reload and first spell equip. */
                        C3D_FrameSync();
                        const unsigned anim[]={5,6,7,1,5,0};
                        for (unsigned j=0;j<sizeof anim/sizeof *anim;j++) {
                            u64 start_equip=osGetTime();
                            osk_body_prepare_menu_clips(anim[j],0,0,0);
                            OSK_LOGI("CTR96 menu prepare anim %u ms %u",anim[j],(unsigned)(osGetTime()-start_equip));
                            start_equip=osGetTime();
                            osk_body_set_equipment(&(OskBodyEquip){.weapon_anim=anim[j]});
                            float duration=osk_body_action_duration(OSK_BODY_ACT_EQUIP);
                            OSK_LOGI("CTR96 equip anim %u ms %u clip %.3f",anim[j],
                                     (unsigned)(osGetTime()-start_equip),duration);
                        }
                        u64 start_magic=osGetTime();
                        osk_body_prepare_menu_clips(8,0,0,0);
                        OSK_LOGI("CTR96 menu prepare staff ms %u",(unsigned)(osGetTime()-start_magic));
                        start_magic=osGetTime();
                        osk_body_set_magic_hands(1,1);
                        OSK_LOGI("CTR96 equip magic ms %u clip %.3f",(unsigned)(osGetTime()-start_magic),
                                 osk_body_action_duration(OSK_BODY_ACT_EQUIP));
                        osk_body_set_magic_hands(0,0);
                        break;
                    }
                }
                if (!gpu_probe107 && cart95==60 && !land_capture("sdmc:/cart95.bgr")) break;
                if (!gpu_probe107 && cart95==735 && !land_capture("sdmc:/ride95.bgr")) break;
            }
            if (gpu_probe107 && !loading93 && scene->transition==OSK_APP_TRANSITION_NONE &&
                !osk_app_ground_pending() && dyn_skin_count) {
                if (!measured_cart107 && cart95>=360) {
                    if (!gpu_series107("cart",mq)) break;
                    measured_cart107=true;
                } else if (measured_cart107 && mq>=60) {
                    if (gpu_series107("crowd",mq)) OSK_LOGI("CTR95 Gpu107 PASS");
                    break;
                }
            }
            if (frames%300==0 || frames==12) {
                OSK_LOGI("CTR95 Helgen frames %u cart %u stage %d",frames,cart95,mq);
                osk_log_flush();
            }
            if ((edited95 && mq>=160) || frames>=18000 || (!cart95 && frames>=1800)) {
                OSK_LOGI("CTR95 Helgen %s stage %d cart %u editor %d",
                    edited95 && mq>=160 && cart95>=735?"PASS":"FAIL",mq,cart95,edited95);
                break;
            }
        }
        if (level_probe95 && frames==12) {
            if (!land_capture("sdmc:/skills95-world.bgr")) break;
            osk_ui_box_enable(1);
            if (requests93_test_container() && requests93_test_lock(false) && probe188() && skills95_probe())
                OSK_LOGI("CTR93 exit probe ready");
            break;
        }
        if (display_probe106 && (frames==4 || frames==5 || frames==7 || frames==10)) {
            u16 w=0,h=0;
            gfxGetFramebuffer(GFX_TOP,GFX_LEFT,&w,&h);
            OSK_LOGI("CTR106 display probe %u source %u output %u",frames,menu93_low?320:400,(unsigned)h);
        }
        if (display_probe106 && frames==5) {
            home93_event(APTHOOK_ONSUSPEND,NULL);
            svcSleepThread(2300000000LL);
            home93_event(APTHOOK_ONRESTORE,NULL);
        }
        if (exit_only && frames==12) {
            if (display_probe106 && !radar_probe109()) break;
            if (lock_probe125 && !requests93_test_lock(true)) break;
            /* A continued slot can be in combat. Use the clean Riverwood
               start for the tests that require idle actors and rest. */
            if (dialogue_probe93) {
                if (!requests93_test_wait()) break;
                if (!ctr93_hooks_test(play_tick)) break;
                if (!talk_probe93()) break;
            }
            if (fe93_continue_probe && hz_file) {
                OSK_LOGI("CTR94 LOD page %d tile %u trees %u buildings %u",
                         hz_page,(unsigned)hz_tile,tree_cards,building_cards);
                if (!land_capture("sdmc:/continue93.bgr")) break;
            }
            if (fe95_editor_probe) {
                if (!cg95_probe()) break;
            } else if (fe93_continue_probe) {
                if (!pause_probe93()) break;
                capture_fav93=true;
                if (!requests93_test_favorites()) break;
                if (!map_probe93()) break;
                if (!quick_probe93()) break;
                if (osk_app_chargen_available() && !cg95_probe()) break;
            }
            /* Model HOME -> Close: no ONRESTORE before teardown. */
            if (display_probe106) home93_event(APTHOOK_ONSUSPEND,NULL);
            OSK_LOGI("CTR93 exit probe ready");
            break;
        }
        u64 now=svcGetSystemTick();
        bool measuring=fg151_indicator && lcd151.alternate;
        unsigned accepted=measuring?lcd151.acks+lcd151.extras:0;
        bool reset=!window || inside!=!!scene->interior || measured152!=measuring;
        if (reset) {
            measured152=measuring;
            firstAck152=accepted;
            output152=0;
            window=now;
            first_frame=frames;
            recent_fps=0;
            fps93_value=0;
        } else if (now-window>=SYSCLOCK_ARM11) {
            recent_fps=(float)(frames-first_frame)*SYSCLOCK_ARM11/(now-window);
            fps93_value=(unsigned)fminf(99.f,fmaxf(1.f,recent_fps+.5f));
            output152=measuring?(unsigned)fminf(60.f,(float)(accepted-firstAck152)*SYSCLOCK_ARM11/(now-window)+.5f):0;
            firstAck152=accepted;
            window=now;
            first_frame=frames;
        }
        const OskDialogueView *d=osk_dialogue_view();
        bool active=d && d->active;
        if (active && !talking) OSK_LOGI("CTR91 play talk %08lx",(unsigned long)d->speaker);
        if (inside!=!!scene->interior) {
            inside=!!scene->interior;
            OSK_LOGI("CTR91 play %s %08lx",inside?"enter":"exit",(unsigned long)scene->location_form);
        }
        if (reset || frames%5==1 || down || wheel_changed188 || active!=talking ||
            (active && (d->turn!=talk_panel93.turn || talk_cursor93(d)!=talk_panel93.selected))) {
            u64 hud_start=svcGetSystemTick();
            home83(d); show83(NULL);
            hud_ticks=svcGetSystemTick()-hud_start;
        }
        talking=active;
        if (frames%150==0) {
            u64 flush_start=svcGetSystemTick();
            OSK_LOGI("CTR91 play frames %u elapsed %lu ms free %lu KiB recent %.2f FPS interior %d",frames,
                     (unsigned long)(osGetTime()-start),(unsigned long)linearSpaceFree()/1024,recent_fps,inside);
            audio_stats_log("play");
            OSK_LOGI("CTR127 rocks %u cover %u thin %u parts %u vertices %u tris %u duplicate vertices avoided %u",
                     rocks126,detail126,thinned127,grassParts127,grassVertices127,grassTris127,duplicates127);
            osk_log_tick();
            flush_ticks=svcGetSystemTick()-flush_start;
        }
        if (meadow138) {
            if (scene->location_form!=0x3c || scene->interior) break;
            city_frame++;
            if (decals143 && (city_frame==60 || city_frame==80 || city_frame==100)) {
                char path[64];
                snprintf(path,sizeof path,"sdmc:/decal143-%u-%u.bgr",city_view,city_frame);
                if (!land_capture(path)) break;
                OSK_LOGI("CTR143 view %u frame %u snow %u rope %u",city_view,city_frame,snow143,rope143);
            }
            if (city_frame==150) {
                char path[64];
                snprintf(path,sizeof path,"sdmc:/meadow138-%u.bgr",city_view);
                if (!decals143 && !land_capture(path)) break;
                OSK_LOGI("CTR138 meadow %u pos %.1f %.1f %.1f parts %u submitted %u",
                         city_view,scene->player_pos[0],scene->player_pos[1],scene->player_pos[2],
                         grassParts127,stats138.submitted);
                if (++city_view==2) {
                    if (decals143) {
                        if (snow143 && rope143) OSK_LOGI("CTR95 Decals PASS");
                    } else if (grassParts127 && (!mode138 || stats138.submitted)) OSK_LOGI("CTR95 Grass PASS");
                    stage=15;
                    break;
                }
                city_frame=0;
                if (osk_app_travel(0x3c,0,decals143?probePos143[city_view]:meadowPos138[city_view],0.f)!=OSK_OK) break;
            }
            continue;
        }
        if (solitude96) {
            if (scene->location_form!=SOLITUDE96 || scene->interior) {
                OSK_LOGI("CTR96 wrong world %08lx",(unsigned long)scene->location_form);
                break;
            }
            city_frame++;
            if (city_walk96) {
                if (!walk_sample96(city_frame,scene)) break;
                if (city_frame<360) continue;
                OSK_LOGI("CTR95 Walk PASS");
                stage=15;
                break;
            }
            if (city_sound96 && !cs96_tick(city_frame)) break;
            if (city_frame==60) city_start=svcGetSystemTick();
            if (city_frame==180) {
                double ms=(svcGetSystemTick()-city_start)*1000.0/SYSCLOCK_ARM11;
                const OskResStats *res=osk_res_stats();
                OSK_LOGI("CTR96 city CPU mesh spill %lu KiB",(unsigned long)(spill_bytes96>>10));
                OSK_LOGI("CTR96 city residency view %u mesh %lu tex %lu terrain %lu KiB pending %lu stalls %lu alloc_fail %lu free %lu draws %lu selected %u skipped %u",
                         city_view,(unsigned long)(res->type[0].resident_bytes>>10),(unsigned long)(res->type[1].resident_bytes>>10),
                         (unsigned long)(res->type[2].resident_bytes>>10),(unsigned long)res->pending,(unsigned long)res->budget_stalls,
                         (unsigned long)res->gpu_alloc_failures,(unsigned long)(linearSpaceFree()>>10),(unsigned long)scene->draws.count,
                         saved.count,screen.skipped);
                OSK_LOGI("CTR96 Solitude view %u world %08lx pos %.0f %.0f %.0f parts %u skins %u omitted %u ms %.2f fps %.2f",
                         city_view,(unsigned long)scene->location_form,scene->player_pos[0],scene->player_pos[1],
                         scene->player_pos[2],screen.last_parts,dyn_skin_count,skin_omitted96,ms,120000./ms);
                char path[48];
                snprintf(path,sizeof path,"sdmc:/solitude96-%u.bgr",city_view);
                if (!screen.last_parts || !land_capture(path)) break;
                osk_log_flush();
                if (++city_view==3) {
                    OSK_LOGI("CTR95 Solitude PASS");
                    stage=15;
                    break;
                }
                city_frame=0;
                window=0;
                if (osk_app_travel(SOLITUDE96,0,city96[city_view],city96[city_view][3])!=OSK_OK) break;
            }
            continue;
        }
        if (!replay) continue;
        /* Let the room's surface textures stream before taking evidence. */
        if (stage!=2 && stage!=12) worldprobe93_capture();
        else if (stage==12 && t>=45) worldprobe93_capture();
        if (stage==3 && !npc93_sample()) break;
        /* Stage 3 includes finding Lucan and 75 frames of his dialogue movie. */
        if (++t>(stage==2?1000:stage==3?375:300)) { OSK_LOGI("CTR91 play timeout stage %u",stage); break; }
        if (!stage && t>=30) { stage=1;t=0; }
        else if (stage==1 && t==78) {
            unsigned before=reused;
            if (!play_frozen93()) break;
            OSK_LOGI("CTR93 frozen redraw reused %u -> %u",before,reused);
            if (!land_capture("sdmc:/arms92.bgr")) break;
            OSK_LOGI("CTR92 arms capture");
        }
        else if (stage==1 && t==80) {
            float dist=hypotf(scene->player_pos[0]-origin[0],scene->player_pos[1]-origin[1]);
            if (!(dist>100)) break;
            OSK_LOGI("CTR91 play move %.1f",dist);
            land_capture("sdmc:/walk92.bgr");
            audio_stats_log("walk");
            home83(NULL); show83("sdmc:/home92.raw");
            OSK_LOGI("CTR91 radar world %08lx units %d",(unsigned long)scene->map_world,units88);
            for (tab83=1;tab83<=MAP83;tab83++) {
                char path[40];
                snprintf(path,sizeof path,"sdmc:/menu92-%d.raw",tab83);
                if (tab83<=MAP83) {
                    for (int step=0;step<(tab83==ITEMS83?130:tab83==MAGIC83?152:75) && tab83;step++) {
                        u32 keys=0,press=0;
                        if (shelf188() && (step==35 || step==49)) {
                            keys=press=KEY_TOUCH;
                            /* Select Healing (third spell) or the next item, then
                             * return to the first row with a direct touch. */
                            touch188((touchPosition){.px=120,.py=step==49?55:tab83==MAGIC83?117:86},&press);
                        }
                        if (tab83==ITEMS83 && (step==76 || step==87 || step==98)) keys=press=KEY_DDOWN;
                        if (tab83==MAGIC83 && step==76) keys=press=KEY_DDOWN;
                        circlePosition turn={.dx=tab83==ITEMS83 && step>=114?120:0};
                        menu84(keys,press,&turn);
                        if (tab83==MAGIC83 && (step==47 || step==73 || step==148)) {
                            OSK_LOGI("CTR91 sign school %d mesh %u sprites %u mapped %u missing %u form %08lx %s",
                                ctr_magic_school(),triangles86,sprites88,mapped86,missing88,(unsigned long)sign88,card.name);
                            land_capture(step==47?"sdmc:/heal92.bgr":step==73?"sdmc:/cry92.bgr":"sdmc:/fire92.bgr");
                        }
                        if (tab83==ITEMS83 && step==113) land_capture("sdmc:/blade92.bgr");
                        if ((tab83==MAGIC83 || tab83==ITEMS83) && (step==33 || step==47 || step==73))
                            OSK_LOGI("CTR91 card %d step %d %s",tab83,step,card.name);
                        if (tab83==ITEMS83 && step==73) land_capture("sdmc:/armor92.bgr");
                        if ((tab83==ITEMS83 || tab83==MAGIC83) && (step==73 || step==128))
                            OSK_LOGI("CTR91 preview %d %08lx triangles %u textured %u %s",tab83,
                                (unsigned long)osk_ui_swf_item(),triangles86,mapped86,card.name);
                        pace_30();
                    }
                    if (!tab83) break;
                    char title[48];
                    snprintf(title,sizeof title,"sdmc:/upper92-%d.bgr",tab83);
                    land_capture(title);
                    OSK_LOGI("CTR91 menu %d movie %d vertices %u",tab83,osk_ui_active(),vertices84);
                }
                show83(path);
            }
            tab83=0;
            if (stream84) { begin84(); close84(); end84(); }
            osk_app_teleport((float[]){21965,-45656,-118},2.35619f);
            stage=2;t=0;
        } else if (stage==2 && inside && scene->location_form==SHOP && t>65 &&
                   osk_quest_get_stage(osk_quest_app_sys(),CLAW_QUEST)>=5) {
            if (!land_capture("sdmc:/shop92.bgr")) break;
            worldprobe93_capture();
            stage=3;t=0;
        } else if (stage==3 && active && d->speaker==LUCAN && t>35) {
            static unsigned conversation_frames;
            if (++conversation_frames<75) continue;
            land_capture("sdmc:/lucan92.bgr");
            home83(d); show83("sdmc:/talk83.raw");
            stage=4;t=0;
        } else if (stage==4 && !active) {
            osk_app_teleport((float[]){-191,-437,0},3.14159f);
            stage=5;t=0;
        } else if (stage==5 && !inside && scene->location_form==0x3c && t>70) {
            land_capture("sdmc:/return92.bgr");
            OSK_LOGI("CTR91 route frames %u elapsed %lu ms",frames,(unsigned long)(osGetTime()-start));
            remote_draws=0;
            prev_uploads=uploads; prev_mapped=screen.mapped;
            if (osk_app_travel(0x3c,0,(float[]){-2900,-43355,6141},1.8f)!=OSK_OK) break;
            stage=6;t=0;
        } else if ((stage==6 || stage==7) && t>100 && remote_draws && screen.last_parts) {
            unsigned statics=osk_app_static_collision(NULL,NULL,NULL,NULL);
            OSK_LOGI("CTR91 region %u x %.1f y %.1f cells %u static %u mapped %u uploads %u resident %u KiB evicted %u free %lu KiB",
                     stage,scene->player_pos[0],scene->player_pos[1],(unsigned)scene->collision_cells,statics,
                     screen.mapped-prev_mapped,uploads-prev_uploads,resident_bytes/1024,evictions,(unsigned long)linearSpaceFree()/1024);
            if (!statics || !scene->collision_cells || uploads==prev_uploads || screen.mapped==prev_mapped ||
                !land_capture(stage==6?"sdmc:/remote92.bgr":"sdmc:/stable92.bgr")) break;
            home83(NULL); show83(stage==6?"sdmc:/remote92.raw":"sdmc:/stable92.raw");
            OSK_LOGI("CTR91 radar world %08lx units %d",(unsigned long)scene->map_world,units88);
            if (stage==7) {
                osk_app_force_weather_now(0x000c8220);
                stage=8;t=0;continue;
            }
            prev_uploads=uploads; prev_mapped=screen.mapped; remote_draws=0;
            if (osk_app_travel(0x3c,0,(float[]){16683,-17984,-4450},0)!=OSK_OK) break;
            stage=7;t=0;
        } else if (stage>=8 && stage<=10 && t==45) {
            OSK_LOGI("CTR93 sky stage %u weather %08lx precipitation %.2f cover %.2f type %d texture %d quads %u stars %u",
                     stage,(unsigned long)scene->weather_form_id,scene->weather_precip,scene->weather_cover,
                     (int)scene->weather_spgd_type,!!scene->weather_spgd_tex,p93_drawn,sky_ctr_stars_drawn);
            if (!land_capture(stage==8?"sdmc:/rain93.bgr":stage==9?"sdmc:/snow93.bgr":"sdmc:/night93.bgr")) break;
            if (stage==10) {
                if (!osk_quest_app_sys()) break;
                osk_app_set_time(12.f);
                camera93_keys[0]=osk_path_key("textures/effects/fxsmokesoftsub01.dds");
                camera93_keys[1]=osk_path_key("textures/effects/fxfluff.dds");
                camera93_keys[2]=osk_path_key("textures/effects/fxpinedroppingssm.dds");
                for (unsigned i=0;i<3;i++)
                    osk_q_visual(osk_quest_app_sys(),camera93_forms[i],0x14,0,-1.f);
                stage=11;t=0;continue;
            }
            if (stage==8) osk_app_force_weather_now(0x000c8221);
            else {
                osk_app_force_weather_now(0x00012f89);
                osk_app_set_time(0.f);
            }
            stage++;t=0;
        } else if (stage==11 && t==100) {
            OSK_LOGI("CTR93 camera sprites fog %u fluff %u needles %u",
                     camera93_sprites[0],camera93_sprites[1],camera93_sprites[2]);
            for (unsigned i=0;i<3;i++)
                osk_q_visual(osk_quest_app_sys(),camera93_forms[i],0x14,0,0.f);
            if (!land_capture("sdmc:/camera93.bgr")) break;
            if (osk_app_travel(0,BARROW,(float[]){-7329.4f,978.9f,573.1f},1.571f)!=OSK_OK) break;
            stage=12;t=0;
        } else if (stage==12 && t==30) {
            /* Face the first chamber's overhead fxambbeamdust group. */
            osk_app_teleport((float[]){-6810,1130,605},.48f);
        } else if (stage==12 && t==90) {
            OSK_LOGI("CTR93 world fire %u beams %u",worldprobe93_fire_draws,worldprobe93_beam_draws);
            if (!scene->interior || scene->location_form!=BARROW || !land_capture("sdmc:/barrow93.bgr")) break;
            if (osk_app_travel(CTR91_WORLD,0,ctr93_spawn,2.35619f)!=OSK_OK) break;
            stage=13;t=0;
        } else if (stage==13 && t>=45 && !scene->interior) {
            stage=14;t=0;
        } else if (stage==14) {
            int result=combat93_check(t,scene);
            if (result<0) break;
            if (result>0) {
                /* Replay only: populate the journal after the unmodified Lucan encounter. */
                OskQuestSys *qs=osk_quest_app_sys();
                if (!qs) break;
                if (!osk_quest_is_running(qs,CLAW_QUEST)) osk_quest_start(qs,CLAW_QUEST);
                if (osk_quest_get_stage(qs,CLAW_QUEST)<10) osk_quest_set_stage(qs,CLAW_QUEST,10);
                tab83=JOURNAL83;
                for (int step=0;step<120 && tab83==JOURNAL83;step++) {
                    circlePosition turn={.dy=step>=86 && step<100?-110:0};
                    menu84(0,0,&turn);
                    pace_30();
                }
                if (tab83!=JOURNAL83 || !land_capture("sdmc:/upper92-5.bgr")) break;
                show83("sdmc:/menu92-5.raw");
                OSK_LOGI("CTR91 menu %d movie %d vertices %u",tab83,osk_ui_active(),vertices84);
                OSK_LOGI("CTR93 journal selected %08lx MS13 stage %d",(unsigned long)journal_quest84(),
                         (int)osk_quest_get_stage(qs,CLAW_QUEST));
                osk_ui_box_enable(1);
                static int answer=-1;
                const char *choices[]={L93(yes),L93(no)};
                if (!osk_ui_box(L93(close_journal),choices,2,answer_probe93,&answer)) break;
                menu84(KEY_DRIGHT,KEY_DRIGHT,NULL);
                show83("sdmc:/choice93.raw");
                if (answer!=-1) break;
                menu84(KEY_A,KEY_A,NULL);
                if (answer!=1 || osk_ui_box_active() || tab83!=JOURNAL83) break;
                OSK_LOGI("CTR93 modal choice 1 journal restored");
                begin84(); close84(); end84();
                tab83=0;
                osk_app_pause(0);
                static OskUiContext probe;
                saves93_ui_context(&probe,scene);
                float hour=scene->hour;
                for (int j=0;j<300 && osk_save_io_busy();j++) {
                    saves93_handle_io(); gspWaitForVBlank();
                }
                if (osk_save_io_busy()) break;
                /* Set the app-save frame once. Polling the worker directly below
                   avoids sample-time autosave ticks changing the latest slot. */
                saves93_frame(&probe,scene,1.f/30,0);
                if (saves93_save(1,&probe)!=1) break;
                for (int j=0;j<300 && osk_save_io_busy();j++) {
                    saves93_handle_io(); gspWaitForVBlank();
                }
                if (osk_app_saves_busy() || osk_save_io_busy() || osk_save_io_latest()!=1) break;
                osk_app_set_time(hour>12?4:20);
                if (!play_tick((OskInput){0}) || fabsf(scene->hour-hour)<1) break;
                float changed=scene->hour;
                if (!saves93_start_load(1)) break;
                int loaded=0;
                for (int j=0;j<300 && !loaded;j++) {
                    loaded=saves93_handle_io(); gspWaitForVBlank();
                }
                if (loaded!=1 || osk_save_io_busy() || !play_tick((OskInput){0}) || fabsf(scene->hour-hour)>.2f) break;
                OSK_LOGI("CTR93 save roundtrip PASS %.3f -> %.3f -> %.3f",hour,changed,scene->hour);
                stage=15;t=0;continue;
            }
        } else if (stage==15 && t==1) {
            if (!requests93_test_book()) break;
            stage=16;t=0;
        } else if (stage==16 && t==1) {
            if (!requests93_test_lock(false)) break;
            stage=17;t=0;
        } else if (stage==17 && t==1) {
            if (!requests93_test_craft()) break;
            stage=18;t=0;
        } else if (stage==18 && t==1) {
            if (!requests93_test_container()) break;
            stage=19;t=0;
        } else if (stage==19 && t==1) {
            if (!requests93_test_barter()) break;
            if (!requests93_test_settings()) break;
            stage=15;break;
        }
    }
finish93:
    /* No restore will wake a suspended mixer. APT's ONEXIT normally
       arrives only after we have already joined the audio thread. */
    if (home115_suspended) ctr_audio_power(APTHOOK_ONEXIT);
    OSK_LOGI("CTR115 exit suspended %d active %d GPU %d closing %d",
             home115_suspended,aptIsActive(),gspHasGpuRight(),aptShouldClose());
    if (city_sound96) cs96_close();
    OSK_LOGI("CTR93 exit begin");
    OSK_LOGI("CTR176 mode %d aliases %u misses %u skipped %u effects %u checked %u errors %u",
             lookup176,aliasHits176,aliasMiss176,refSkips176,abilityHits176,checks176,errors176);
    OSK_LOGI("CTR175 rag frames %u jobs %u sun absent %u fallback %u",
             ragFrames175,ragJobs175,sunMiss175,sunFallback175);
    OSK_LOGI("CTR173 palettes %u/%u bones %u/%u packed %u/%u",
             work172.core2.palettes,work172.core3.palettes,work172.core2.bones,work172.core3.bones,
             work172.core2.packed,work172.core3.packed);
    OSK_LOGI("CTR172 frames %u starts %u core2 %u core3 %u overflow %u",
             work172.frames,work172.starts,work172.core2.vertices,work172.core3.vertices,work172.overflow);
    OSK_LOGI("CTR170 pool %u loads %u hits %u draws %u indices %u resets %u",pool170?POOL170:0,loads170,hits170,draws170,indices170,resets170);
    OSK_LOGI("CTR169 stride %u parts %u wide %u switches %u saved %u",stride169,parts169,wide169,switches169,CAP*(8-stride169));
    OSK_LOGI("CTR168 skin parts %u lit %u",skins168,lit168);
    select168(0);
    OSK_LOGI("CTR96 general subtitles lines %u draws %u",sub96_lines,sub96_draws);
    osk_log_flush();
    saves93_shutdown();
    if (plates88) { linearFree(plates88); plates88=NULL; }
    if (plates_file88) { fclose(plates_file88); plates_file88=NULL; }
    plate88_index=-1;
    if (chart88) { fclose(chart88); chart88=NULL; }
    audio_stats_log("end");
    OSK_LOGI("CTR96 FX reused %u of %u vertices",fx_reuse96,fx_total96);
    OSK_LOGI("CTR96 Maestro ready %d ramps %u draws %u vertices %u",ma96.ready,ma96.count,ma96.draws,ma96.vertices);
    OSK_LOGI("CTR96 FX vertices lit %u palette %u light_or_falloff %u simple %u",
             fx_lit96,fx_palette96,fx_view96,fx_simple96);
    OSK_LOGI("CTR96 texture cache %u KiB compact %u allocation failures %u",resident_bytes/1024,compact96,alloc_fail96);
    OSK_LOGI("CTR110 uploads ETC1 %u ETC1A4 %u raw %u evicted %u",etc110,alpha110,raw110,evictions);
    OSK_LOGI("CTR112 short draws %u strips %u matrices %u",shortDraws112,orderedDraws112,matrixLoads112);
    OSK_LOGI("CTR111 early draws %u horizon hits %u builds %u overflow %u static jobs %u skin jobs %u",
             earlyDraws111,hz111.hits,hz111.builds,hz111.overflows,staticJobs111,skinJobs111);
    OSK_LOGI("CTR93 skin vertices %u cached attributes %u rigid fast %u",skin_vertices,skin_cached,skin_rigid);
    OSK_LOGI("CTR96 GPU skin vertices %u command peak %.3f",skin_gpu_vertices,skin_cmd_peak);
    OSK_LOGI("CTR163 capacity %u extended %u large %u small %u total %u",
             extra163,extended163,large163,small163,skin_vertices);
    OSK_LOGI("CTR108 short binds %u skipped state %u texture %u",short_binds108,skipped_state108,skipped_tex108);
    OSK_LOGI("CTR96 skin attributes recovered %u",skin_copied96);
    OSK_LOGI("CTR122 bone hits %u trigger hits %u misses %u",reused119,range_hits122,range_misses122);
    OSK_LOGI("CTR122 late %u avg wait %.3f ms probes %u unflushed vertices %u sorted %u resident checks %u door queries %u rows %u",
             late118,late118?1000.0*wait118/SYSCLOCK_ARM11/late118:0.,probes119,saved119,sorted120,inspected121,queries122,visited122);
    OSK_LOGI("CTR117 interior skips parts %u vertices %u indices %u missing surfaces %u waiting %u",
             indoor_parts117,indoor_vertices117,indoor_indices117,indoor_maps117,indoor_wait117);
    OSK_LOGI("CTR142 interior decals %u impdirt %u impwall %u",decalDraws142,dirtDraws142,wallDraws142);
    OSK_LOGI("CTR143 exterior decals %u total snow %u rope %u",exterior143,snow143,rope143);
    OSK_LOGI("CTR136 grass peak %u bytes builds %u us %u expanded %u stored %u peak sprites %u sprite arena %u",
             stats138.peak,stats138.builds,stats138.us,stats138.expanded,stats138.stored,stats138.peakSprites,
             (unsigned)(sizeof(dyn_arena[0]->ptc_v)+sizeof(dyn_arena[0]->ptc_uv)+sizeof(dyn_arena[0]->ptc_idx)));
    for (unsigned j=0;j<TYPES138;j++) if (stats138.byType[j])
        OSK_LOGI("CTR136 type %u instances %u compact %u",j,stats138.byType[j],stats138.compact[j]);
    OSK_LOGI("CTR138 end built %u submitted %u draws %u passes %u peak %u",stats138.points,
             stats138.submitted,stats138.draws,stats138.passes,stats138.peakPoints);
    OSK_LOGI("CTR135 end matrices %u/%u skipped %u blended %u gaze %u light %u/%u",
             hits132,checked132,skipped133,blended133,deferred134,light_hits135,light_checks135);
    OSK_LOGI("CTR131 end edges %u builds %u overflow %u",submitted131,builds131,overflow131);
    OSK_LOGI("CTR130 end pinned %u held %u packed vertices %u draws %u",pinned128,held129,packed130,draws130);
    OSK_LOGI("CTR127 end rocks %u cover %u thin %u parts %u vertices %u tris %u duplicate vertices avoided %u",
             rocks126,detail126,thinned127,grassParts127,grassVertices127,grassTris127,duplicates127);
    OSK_LOGI("CTR114 backface batches %u reduced skin parts %u vertices saved %u",
             work109.culled_batches,reduced114,verticesSaved114);
    OSK_LOGI("CTR93 actor colors FaceGen %u skin %u hair %u",dyn_face_draws,dyn_skin_tints,dyn_hair_draws);
    /* On HOME -> Close the suspend hooks have already drained the queue.
       Never begin or submit a frame after handing the GPU to the menu. */
    bool fence115=!home115_suspended && gspHasGpuRight();
    cancel151();
    OSK_LOGI("CTR115 exit frame fence %d",fence115);
    acquired=false;
    if (fence115) acquire_frame();
    close84();
    osk_ui_swf_shutdown();
    for (int i=1;i<PAGES84;i++) free84(i);
    if (stream84) { linearFree(stream84); stream84=NULL; }
    if (fence115) C3D_FrameEnd(GX_CMDLIST_FLUSH);
    acquired=false;
    OSK_LOGI("CTR93 exit saves and UI released");
    osk_log_flush();
    OSK_LOGI("CTR91 play %s frames %u elapsed %lu ms empty %u IO errors %lu",
             !replay || (exit_only?frames==12:stage==15)?"end":"failed",frames,start?(unsigned long)(osGetTime()-start):0ul,
             screen.empty,(unsigned long)osk_file_read_errors()+read_errors);
    OSK_LOGI("CTR161 lists %u cards %u moved %u early %u",lists161,cards161,moves161,early161);
    OSK_LOGI("CTR91 GPU kicks %u lead %.3f ms wait %.3f ms",kick_frames,
             1000.*kick_ticks/SYSCLOCK_ARM11/(kick_frames?kick_frames:1),
             1000.*wait_ticks/SYSCLOCK_ARM11/(screen.submitted?screen.submitted:1));
    OSK_LOGI("CTR153 late %u third %u fast %u cuts %u gaps %u/%u/%u replaced_extra %u",
        fg151.late,fg151.third,fg151.fast,fg151.cuts,(unsigned)lcd151.gaps[0],
        (unsigned)lcd151.gaps[1],(unsigned)lcd151.gaps[2],(unsigned)lcd151.lostExtra);
    OSK_LOGI("CTR152 first person pairs %u skin %u rigid %u",pairs152,parts152,rigid152);
    OSK_LOGI("CTR151 attempts %u generated %u guard %u busy %u nomem %u real_ack %u extra_ack %u replaced %u",
        fg151.attempts,fg151.generated,fg151.guard,fg151.busy,fg151.nomem,
        (unsigned)lcd151.acks,(unsigned)lcd151.extras,(unsigned)lcd151.replaced);
    double ms149=1000./SYSCLOCK_ARM11/(stat149.jobs?stat149.jobs:1);
    OSK_LOGI("CTR157 groups %u indices %u skipped %u prefetched %u used %u bytes %u load_us %u",
             groups157,checks157,skipped157,warm157,used157,bytes157,(unsigned)trace_us(readTicks157));
    OSK_LOGI("CTR156 frames %u assisted %u main_vertices %u worker_vertices %u wall_us %u main_us %u",
             work156.frames,work156.mainFrames,work156.mainVertices,work156.workerVertices,
             (unsigned)trace_us(work156.elapsed),(unsigned)trace_us(work156.mainTicks));
    OSK_LOGI("CTR149 jobs %u fences %u wall %.3f blocked %.3f overlap %.3f join %.3f ms",
        stat149.jobs,stat149.fences,stat149.elapsed*ms149,stat149.blocked*ms149,
        stat149.overlap*ms149,stat149.join*ms149);
    OSK_LOGI("CTR91 triangles base %u lod_saved %u clip_saved %u sent %u",base_tri,lod_saved,clip_saved,screen.tris);
    OSK_LOGI("CTR91 land cache hits %u builds %u",land_hits,land_builds);
    OSK_LOGI("CTR91 batch reuse %u of %u",reused,screen.model_frames);
    OSK_LOGI("CTR91 lod fallback %u matched %u to3d %u to2d %u",lod_fallback,lod_matched,lod_to3d,lod_to2d);
    OSK_LOGI("CTR91 visibility candidates %u budget %u lost %u alpha %u kept %u",
             candidates_seen,budget_skips,budget_lost,alpha_skips,kept_parts);
    OSK_LOGI("CTR91 packets hits %u misses %u avoided %u occluded %u",packet_hits,packet_misses,avoided,occluded);
    OSK_LOGI("CTR171 whole %u merged %u indices %u relocated %u large %u",
             runs171.whole,runs171.merged,runs171.indices,runs171.relocated,runs171.large);
    OSK_LOGI("CTR91 index hits %u misses %u copied %u",index_hits,index_misses,index_copied);
    OSK_LOGI("CTR93 draws player %u other skins %u animated FX %u falloff %u palette %u",
             dyn_body_parts,dyn_skin_parts-dyn_body_parts,dyn_animated_fx,dyn_falloff_fx,dyn_palette_fx);
    OSK_LOGI("CTR92 dynamic skin %u fx %u sprites %u calls %u verts %u/%u/%u missing %u actors %s",
             dyn_skin_parts,dyn_fx_parts,dyn_sprites,dyn_calls,dyn_skin_total,dyn_fx_total,dyn_ptc_total,
             dyn_missing,resident_skip?"engine":"resident");
    OSK_LOGI("CTR91 fully inside %u",inside_parts);
    OSK_LOGI("CTR91 prepared before wait %u wraps %u",prepared,wrap_waits);
    OSK_LOGI("CTR91 arena gaps %u outside %u",gap_reuses,gap_vertices);
    OSK_LOGI("CTR154 windows %u moved %u outside %u peak %u compact_us %u",
             arena154.windows,arena154.moved,arena154.avoided,arena154.peak,(unsigned)trace_us(arena154.ticks));
    OSK_LOGI("CTR91 vertices built %u retained %u log handoffs %lu",built_vertices,retained_vertices,
             (unsigned long)osk_log_stats()->handoffs);
    OSK_LOGI("CTR91 static transforms %u parts %u vertices",transformed_parts,transformed_vertices);
    OSK_LOGI("CTR91 LAND rejected %u sent %u",land_rejected,screen.draws);
    OSK_LOGI("CTR91 distant %u triangles saved %u",distant_draws,distant_draws*(coarse_count-distant_count)/3);
    OSK_LOGI("CTR91 sky %u trees %u buildings %u water %u",sky_frames,tree_cards,building_cards,wet_cells);
    OSK_LOGI("CTR91 scaled %u",scaled_frames);
    memory("play shutdown");
}
