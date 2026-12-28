// One row per limiter interval, including the previous HUD and event loop.
// The first six durations partition total. Other columns overlap them.
enum { TRACE_ROWS=4096, TRACE_COLS=25 };
// Frame comes from the ring index. Pack mode, requested (at most one
// 30 Hz period in us) and the total's rounding correction into one word.
typedef struct {
    u32 meta,parts[6],rest[TRACE_COLS-10];
} TraceRow;
static TraceRow trace_rows[TRACE_ROWS];
_Static_assert(sizeof(TraceRow)==88,"trace storage");
_Static_assert(((SYSCLOCK_ARM11+29)/30)*1000000ULL/SYSCLOCK_ARM11<=65535,"pace_30");
static unsigned trace_count,trace_slow,trace_peak;
static u64 trace_last,hud_ticks,flush_ticks;
static CtrWaitTicks trace_wait;
static OskFileSyncStats trace_fs;

static u32 trace_us(u64 ticks) {
    return ticks*1000000ULL/SYSCLOCK_ARM11;
}

// Six truncated durations normally undershoot total by 0..5 us. Even
// if ticks*1000000 wraps, the six u64 numerators sum to the total's
// numerator plus k*2^64 (0<=k<=5). Adding k*floor(2^64/clock) back
// leaves a correction in [-5,5], with all us arithmetic modulo 2^32.
static const u32 trace_wrap_us=(u32)((~0ULL/SYSCLOCK_ARM11)+
                                    (~0ULL%SYSCLOCK_ARM11==SYSCLOCK_ARM11-1));

static void trace_store(TraceRow *dst,const u32 *r) {
    u32 correction=r[2]+5;
    for (unsigned j=0;j<6;j++) correction-=r[3+j];
    unsigned wraps=0;
    while (correction>10 && wraps<5) {
        correction+=trace_wrap_us;
        wraps++;
    }
    dst->meta=r[1] | (r[9]<<2) | (wraps<<18) | (correction<<21);
    memcpy(dst->parts,r+3,sizeof dst->parts);
    memcpy(dst->rest,r+10,sizeof dst->rest);
}

static void trace_load(u32 *r,unsigned i) {
    const TraceRow *src=&trace_rows[i%TRACE_ROWS];
    u32 meta=src->meta;
    r[0]=i+1;
    r[1]=meta&3;
    r[2]=(meta>>21)-5-((meta>>18)&7)*trace_wrap_us;
    memcpy(r+3,src->parts,sizeof src->parts);
    for (unsigned j=0;j<6;j++) r[2]+=r[3+j];
    r[9]=(meta>>2)&65535;
    memcpy(r+10,src->rest,sizeof src->rest);
}

static void trace_begin(void) {
    trace_wait=ctr_wait;
    trace_fs=*osk_file_game_thread_stats();
    trace_last=svcGetSystemTick();
}

static void trace_frame(u64 begin,u64 app,u64 prof,u64 render,u64 pace,u64 models,
                        u64 wait,unsigned loaded,unsigned wraps,bool drawn) {
    u64 end=svcGetSystemTick();
    const OskFileSyncStats *fs=osk_file_game_thread_stats();
    unsigned mode=!drawn?3:scene->interior?2:scale_scene && low_target?1:0;
    u32 row[]={
        trace_count+1,mode,trace_us(end-trace_last),trace_us(begin-trace_last),
        trace_us(app-begin),trace_us(prof-app),trace_us(render-prof),trace_us(pace-render),
        trace_us(end-pace),trace_us(pace_requested),trace_us(wait_ticks-wait),
        drawn?(u32)(gpu_previous_ms*1000):0,trace_us(models),drawn?trace_us(submit_ticks):0,
        fs->us-trace_fs.us,fs->reads-trace_fs.reads,fs->bytes-trace_fs.bytes,
        trace_us(ctr_wait.write-trace_wait.write),trace_us(ctr_wait.lock-trace_wait.lock),
        trace_us(ctr_wait.sem-trace_wait.sem),trace_us(ctr_wait.sleep-trace_wait.sleep),
        uploads-loaded,wrap_waits-wraps,trace_us(hud_ticks),trace_us(flush_ticks)
    };
    _Static_assert(sizeof row==TRACE_COLS*sizeof(u32),"trace schema");
    trace_store(&trace_rows[trace_count++%TRACE_ROWS],row);
    /* Report the worst continuous gameplay interval in each 100-frame
       block. Keep diagnostics in the normal text log, without SD writes
       from the model thread. IO, queue and join overlap the main phases. */
    if (profile144) {
        static unsigned frames,over33,over50,peak[TRACE_COLS],built,moved,land;
        static u64 join,compact;
        static unsigned peakBuilt,peakMoved,peakLand,peakJoin,peakCompact;
        static unsigned peak155[8],ram155,sd155;
        static u64 terrain155;
        if (drawn && previous139 && begin-previous139<SYSCLOCK_ARM11/2 && row[3]<50000) {
            ram155+=cost155.ram;
            sd155+=cost155.reads;
            terrain155+=cost155.terrain;
            over33+=row[2]>33333;
            over50+=row[2]>50000;
            if (row[2]>peak[2]) {
                memcpy(peak,row,sizeof peak);
                peakBuilt=built_vertices-built;
                peakMoved=arena154.moved-moved;
                peakLand=land_builds-land;
                peakJoin=trace_us(stat149.join-join);
                peakCompact=trace_us(arena154.ticks-compact);
                unsigned detail[]={trace_us(cost155.exterior),trace_us(cost155.terrain),
                    trace_us(cost155.seams),trace_us(cost155.actors),trace_us(cost155.output),
                    trace_us(cost155.sd),cost155.ram,cost155.reads};
                memcpy(peak155,detail,sizeof detail);
            }
            if (++frames==100) {
                OSK_LOGI("CTR154 over33 %u over50 %u peak %u frame %u outer %u app %u prepare %u render %u models %u queue %u join %u io %u reads %u built %u moved %u compact %u land %u",
                    over33,over50,peak[2],peak[0],peak[3],peak[4],peak[5],peak[6],peak[12],
                    peak[10],peakJoin,peak[14],peak[15],peakBuilt,peakMoved,peakCompact,peakLand);
                OSK_LOGI("CTR155 frame %u exterior %u terrain %u seams %u actors_fx %u output %u sd_us %u ram %u reads %u | window ram %u reads %u terrain_us %u",
                    peak[0],peak155[0],peak155[1],peak155[2],peak155[3],peak155[4],
                    peak155[5],peak155[6],peak155[7],ram155,sd155,(unsigned)trace_us(terrain155));
                ram155=sd155=terrain155=0;
                frames=over33=over50=peak[2]=0;
            }
        }
        built=built_vertices; moved=arena154.moved; land=land_builds;
        join=stat149.join; compact=arena154.ticks;
    }
    if (drawn) {
        trace_slow+=row[2]>60000;
        if (row[2]>trace_peak) trace_peak=row[2];
    }
    trace_last=end;
    trace_fs=*fs;
    trace_wait=ctr_wait;
    hud_ticks=flush_ticks=0;
}

static void trace_save(void) {
    unsigned n=trace_count<TRACE_ROWS?trace_count:TRACE_ROWS;
    FILE *fp=fopen("sdmc:/OpenSK93.csv","w");
    if (!fp) { OSK_LOGE("CTR91 trace open failed"); return; }
    static char buffer[32768];
    setvbuf(fp,buffer,_IOFBF,sizeof buffer);
    fputs("frame,mode,total,outer,app,prof,render,post,pace,requested,gpu_wait,gpu_prev,"
          "models,submit,io,reads,bytes,write,lock,sem,sleep,uploads,wraps,hud,flush\n",fp);
    for (unsigned i=trace_count-n;i<trace_count;i++) {
        u32 r[TRACE_COLS];
        trace_load(r,i);
        for (unsigned j=0;j<TRACE_COLS;j++)
            fprintf(fp,"%lu%c",(unsigned long)r[j],j+1==TRACE_COLS?'\n':',');
    }
    int error=ferror(fp);
    if (fclose(fp) || error) { OSK_LOGE("CTR91 trace write failed"); return; }
    OSK_LOGI("CTR91 trace rows %u ticks %u drawn_over60 %u peak_us %u",n,trace_count,trace_slow,trace_peak);
}
