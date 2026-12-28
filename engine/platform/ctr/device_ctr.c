/* CTR audio output device: stereo 48 kHz PCM16 mixed by engine/audio, played through
 * libctru ndsp and the embedded OpenDSP firmware.  OpenDSP replaces the dumped DSP
 * image, so a retail console needs no dspfirm.cdc. Channel 0 carries the
 * software mix. Fixed-rate channels avoid retuning PCM already in flight. */
#include "audio/device.h"
#include "audio/audio.h"
#include "core/log.h"

#include <3ds.h>
#include "timing.h"
#include <opendsp.h>
#include <stdatomic.h>
#include <string.h>

#define CTR_AUDIO_CHANNEL 0
#define CTR_AUDIO_BUFFERS 5
static const unsigned rates[] = {22050,22050,22050,22050,32000,32000,32000,32000,11025,11025};
enum { LANES=sizeof rates/sizeof rates[0], PCM_STRIDE=352, SLOTS=CTR_AUDIO_BUFFERS+1 };
bool ctr_dsp_enabled=true;
typedef struct {
    ndspWaveBuf wave[CTR_AUDIO_BUFFERS];
    unsigned frames, owner;
    int debt;
} DspLane;
static struct {
    DspLane lane[LANES];
    s16 *pcm;
    unsigned blocks[OSK_SCAT_COUNT], drained, active, peak, slot, full;
} dsp;

static struct {
    bool open;
    u32 grain;
    u32 stride;
    s16 *pcm;
    ndspWaveBuf wave[CTR_AUDIO_BUFFERS];
    unsigned next;
    unsigned writes;
    unsigned drained;
    u32 dropped0;
} D;

static unsigned s_open_attempts, s_open_failures;
static atomic_uint power_state;

static s16 *lane_pcm(unsigned i)
{
    return dsp.pcm+2*PCM_STRIDE*(dsp.slot*LANES+i);
}

bool ctr_dsp_voice(u32 slot, u32 category, u32 rate, const s16 *left, const s16 *right,
                   u32 count, u32 frames, s32 l0, s32 l1, s32 r0, s32 r1)
{
    if (!dsp.pcm || frames!=D.grain || !count || count>PCM_STRIDE || category>=OSK_SCAT_COUNT) return false;
    unsigned index=LANES;
    for (unsigned i=0;i<LANES;i++) {
        DspLane *lane=&dsp.lane[i];
        if (rate!=rates[i] || lane->frames) continue;
        /* Bound skew across changes of voice/phase. A silent block pays
           back any fractional source frames accumulated on this channel. */
        int debt=lane->debt+(int)(frames*rate)-(int)(count*48000);
        if (debt>96000 || debt< -96000) continue;
        if (lane->owner==slot+1) { index=i; break; }
        if (index==LANES || !lane->owner) index=i;
    }
    if (index==LANES) { dsp.full++; return false; }
    DspLane *lane=&dsp.lane[index];
    s16 *dst=lane_pcm(index);
    s32 l=l0<<15, r=r0<<15;
    const s32 dl=(l1-l0)*32768/(s32)count, dr=(r1-r0)*32768/(s32)count;
    for (u32 i=0;i<count;i++,l+=dl,r+=dr) {
        dst[2*i]=(s16)((left[i]*(l>>15))>>15);
        dst[2*i+1]=(s16)((right[i]*(r>>15))>>15);
    }
    lane->frames=count;
    lane->owner=slot+1;
    dsp.blocks[category]++;
    if (++dsp.active>dsp.peak) dsp.peak=dsp.active;
    return true;
}

static bool reusable(const ndspWaveBuf *w)
{
    return w->status==NDSP_WBUF_FREE || w->status==NDSP_WBUF_DONE;
}

static bool lanes_ready(void)
{
    if (dsp.pcm) for (unsigned i=0;i<LANES;i++)
        if (!reusable(&dsp.lane[i].wave[D.next])) return false;
    return true;
}

static void submit_lanes(unsigned prev)
{
    /* One extra PCM slot stays writable while the rest are queued. The single
       immutable silence block covers idle channels without clearing them. */
    if (dsp.active) DSP_FlushDataCache(lane_pcm(0),LANES*PCM_STRIDE*4);
    for (unsigned i=0;i<LANES;i++) {
        DspLane *lane=&dsp.lane[i];
        ndspWaveBuf *w=&lane->wave[D.next];
        if (D.writes && lane->wave[prev].status==NDSP_WBUF_DONE) dsp.drained++;
        lane->debt+=(int)(D.grain*rates[i]);
        if (lane->frames) {
            w->nsamples=lane->frames;
            w->data_pcm16=lane_pcm(i);
        } else {
            lane->owner=0;
            w->nsamples=lane->debt/48000;
            w->data_pcm16=dsp.pcm+2*PCM_STRIDE*LANES*SLOTS;
        }
        lane->debt-=(int)(w->nsamples*48000);
        lane->frames=0;
        ndspChnWaveBufAdd(i+1,w);
    }
    dsp.active=0;
    dsp.slot=(dsp.slot+1)%SLOTS;
}

/* APT suspends the DSP while the mixer thread can still be scheduled.
 * HOME and lid sleep can overlap; only resume once both have ended. */
void ctr_audio_power(APT_HookType event)
{
    switch (event) {
    case APTHOOK_ONSUSPEND: atomic_fetch_or(&power_state, 1u); break;
    case APTHOOK_ONRESTORE: atomic_fetch_and(&power_state, ~1u); break;
    case APTHOOK_ONSLEEP:   atomic_fetch_or(&power_state, 2u); break;
    case APTHOOK_ONWAKEUP:  atomic_fetch_and(&power_state, ~2u); break;
    case APTHOOK_ONEXIT:    atomic_fetch_or(&power_state, 4u); break;
    default: break;
    }
}

static void ctr_audio_report_failure(Result r)
{
    s_open_failures++;
    if (s_open_attempts <= 3 || (s_open_attempts % 60) == 0)
        OSK_LOGW("CTR audio: OpenDSP/ndsp open failed %08lx (attempt %u)", (unsigned long)r, s_open_attempts);
}

/* Never wait on the log writer from the real-time mix loop. */
static atomic_uint output_dropped,output_drained,lanes_drained;
void ctr_audio_report_output(void)
{
    OSK_LOGI("CTR96 output dropped %u drained %u lanes %u",
             atomic_load(&output_dropped),atomic_load(&output_drained),atomic_load(&lanes_drained));
}

/* One producer (mixer), one consumer (game). Never log or wait for the
 * consumer from the mixer. Times are elapsed ticks, including preemption. */
bool ctr_profile147;
typedef struct {
    u64 mix,send,sleep,peak;
    unsigned n,over,immediate,drains;
    int core;
} Mix147;
static Mix147 current147,published147;
static atomic_bool ready147;
static u64 previous147;

void ctr_report147(void) {
    if (!atomic_load(&ready147)) return;
    Mix147 w=published147;
    atomic_store(&ready147,false);
    double ms=1000./SYSCLOCK_ARM11;
    OSK_LOGI("CTR147 core %d blocks %u mix %.3f send %.3f sleep %.3f sleep_pct %.2f peak %.3f over %u immediate %u drains %u",
        w.core,w.n,w.mix*ms/w.n,w.send*ms/w.n,w.sleep*ms/w.n,
        100.*w.sleep/(w.mix+w.send+w.sleep),w.peak*ms,w.over,w.immediate,w.drains);
}

int osk_audio_device_open(u32 grain)
{
    if (D.open) return 0;
    if (!grain || grain > OSK_AUDIO_MAX_GRAIN) return -1;
    s_open_attempts++;
    Result r = opendspInit();
    if (R_FAILED(r)) {
        ctr_audio_report_failure(r);
        return -1;
    }
    u32 caps = 0;
    u16 fw = 0;
    opendspGetCapabilities(&caps);
    opendspGetFirmwareVersion(&fw);
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspSetClippingMode(NDSP_CLIP_SOFT);
    ndspSetMasterVol(1.0f);
    ndspChnReset(CTR_AUDIO_CHANNEL);
    ndspChnInitParams(CTR_AUDIO_CHANNEL);
    ndspChnSetFormat(CTR_AUDIO_CHANNEL, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetRate(CTR_AUDIO_CHANNEL, 48000.0f);
    ndspChnSetInterp(CTR_AUDIO_CHANNEL, NDSP_INTERP_POLYPHASE);
    float mix[12] = {0};
    mix[0] = mix[1] = 1.0f;
    ndspChnSetMix(CTR_AUDIO_CHANNEL, mix);
    const u32 bytes = grain * 4u;
    D.stride = (bytes + 31u) & ~31u;
    D.pcm = linearMemAlign((size_t)D.stride * CTR_AUDIO_BUFFERS, 128);
    if (!D.pcm) {
        OSK_LOGW("CTR audio: no linear memory for %u x %u PCM bytes", (unsigned)CTR_AUDIO_BUFFERS, (unsigned)D.stride);
        opendspExit();
        return -1;
    }
    memset(D.wave, 0, sizeof D.wave);
    memset(D.pcm, 0, (size_t)D.stride * CTR_AUDIO_BUFFERS);
    for (unsigned i = 0; i < CTR_AUDIO_BUFFERS; i++) {
        D.wave[i].data_vaddr = (u8 *)D.pcm + i * D.stride;
        D.wave[i].nsamples = grain;
        D.wave[i].looping = false;
    }
    D.grain = grain;
    memset(&dsp,0,sizeof dsp);
    if (ctr_dsp_enabled && grain==512) {
        unsigned size=4*PCM_STRIDE*(LANES*SLOTS+1);
        dsp.pcm=linearMemAlign(size,128);
        if (dsp.pcm) {
            memset(dsp.pcm,0,size);
            DSP_FlushDataCache(dsp.pcm,size);
            for (unsigned i=0;i<LANES;i++) {
                ndspChnReset(i+1);
                ndspChnInitParams(i+1);
                ndspChnSetFormat(i+1,NDSP_FORMAT_STEREO_PCM16);
                ndspChnSetRate(i+1,rates[i]);
                ndspChnSetInterp(i+1,NDSP_INTERP_POLYPHASE);
                ndspChnSetMix(i+1,mix);
                ndspChnSetPaused(i+1,false);
            }
        } else {
            OSK_LOGW("CTR96 no linear memory for DSP channels, using software mix");
        }
    }
    D.next = 0;
    D.writes = 0;
    D.drained = 0;
    D.dropped0 = ndspGetDroppedFrames();
    atomic_store(&output_dropped,0);
    atomic_store(&output_drained,0);
    atomic_store(&lanes_drained,0);
    D.open = true;
    ndspChnSetPaused(CTR_AUDIO_CHANNEL, false);
    OSK_LOGI("CTR audio OpenDSP fw %04x caps %08lx mailbox %d, %u Hz stereo PCM16, grain %u x %u",
             (unsigned)fw, (unsigned long)caps, !!(caps & OPENDSP_CAP_FIRMWARE),
              48000u, (unsigned)grain, (unsigned)CTR_AUDIO_BUFFERS);
    previous147=0;
    current147=(Mix147){0};
    return 0;
}

int osk_audio_device_write(const s16 *buf)
{
    if (!D.open || !D.pcm || !buf) return -1;
    u64 enter147=ctr_profile147?svcGetSystemTick():0,sleep147=0;
    unsigned drained147=D.drained;
    ndspWaveBuf *w = &D.wave[D.next];
    u32 spins = 0;
    for (;;) {
        unsigned state = atomic_load(&power_state);
        if ((state & 4u) || aptShouldClose()) {
            for (unsigned i=0;i<LANES;i++) dsp.lane[i].frames=0;
            dsp.active=0;
            svcSleepThread(5000000);
            return 0; /* let the mixer observe quit without reopening ndsp */
        }
        if (state) {
            previous147=0;
            spins = 0;
            svcSleepThread(5000000);
            continue;
        }
        if (reusable(w) && lanes_ready()) break;
        if (++spins > 2000u) {
            OSK_LOGW("CTR audio: wave buffer stuck in status %u", (unsigned)w->status);
            return -1;
        }
        u64 before147=ctr_profile147?svcGetSystemTick():0;
        svcSleepThread(1000000);
        if (ctr_profile147) sleep147+=svcGetSystemTick()-before147;
    }
    const u32 bytes = D.grain * 4u;
    memcpy(w->data_pcm16, buf, bytes);
    DSP_FlushDataCache(w->data_pcm16, bytes);
    w->nsamples = D.grain;
    w->looping = false;
    /* If even the newest submission finished, the PCM queue ran dry.
     * Mixer underruns count missing source blocks, independent of this queue. */
    unsigned prev = (D.next + CTR_AUDIO_BUFFERS - 1u) % CTR_AUDIO_BUFFERS;
    if (D.writes && D.wave[prev].status == NDSP_WBUF_DONE) D.drained++;
    if (dsp.pcm) submit_lanes(prev);
    ndspChnWaveBufAdd(CTR_AUDIO_CHANNEL, w);
    D.next = (D.next + 1u) % CTR_AUDIO_BUFFERS;
    D.writes++;
    if (!(D.writes%64)) {
        atomic_store(&output_dropped,ndspGetDroppedFrames()-D.dropped0);
        atomic_store(&output_drained,D.drained);
        atomic_store(&lanes_drained,dsp.drained);
    }
    if (ctr_profile147) {
        u64 now=svcGetSystemTick();
        if (previous147 && D.writes>CTR_AUDIO_BUFFERS) {
            u64 mix=enter147-previous147,send=now-enter147-sleep147;
            Mix147 *w=&current147;
            w->mix+=mix;
            w->sleep+=sleep147;
            w->send+=send;
            if (mix+send>w->peak) w->peak=mix+send;
            w->over+=mix+send>(u64)SYSCLOCK_ARM11*D.grain/48000;
            w->immediate+=!spins;
            w->drains+=D.drained-drained147;
            if (++w->n==128) {
                if (!atomic_load(&ready147)) {
                    w->core=svcGetProcessorID();
                    published147=*w;
                    atomic_store(&ready147,true);
                }
                *w=(Mix147){0};
            }
        } else current147=(Mix147){0};
        previous147=svcGetSystemTick();
    }
    return 0;
}

void osk_audio_device_close(void)
{
    if (!D.open) return;
    ndspChnSetPaused(CTR_AUDIO_CHANNEL, true);
    ndspChnWaveBufClear(CTR_AUDIO_CHANNEL);
    if (dsp.pcm) for (unsigned i=0;i<LANES;i++) {
        ndspChnSetPaused(i+1,true);
        ndspChnWaveBufClear(i+1);
    }
    opendspStats st;
    memset(&st, 0, sizeof st);
    st.struct_size = sizeof st;
    const bool stats_ok = !atomic_load(&power_state) && dspIsComponentLoaded() &&
                          R_SUCCEEDED(opendspGetStats(&st, true));
    const u32 dropped = ndspGetDroppedFrames() - D.dropped0;
    D.open = false;
    opendspExit();
    if (dsp.pcm) {
        linearFree(dsp.pcm);
        dsp.pcm=NULL;
        OSK_LOGI("CTR96 DSP music blocks %u drained %u ambient %u sfx %u speech %u ui %u peak %u fallback %u",
                 dsp.blocks[OSK_SCAT_MUSIC],dsp.drained,dsp.blocks[OSK_SCAT_AMBIENT],
                 dsp.blocks[OSK_SCAT_SFX],dsp.blocks[OSK_SCAT_VOICE],dsp.blocks[OSK_SCAT_UI],dsp.peak,dsp.full);
    }
    if (D.pcm) linearFree(D.pcm);
    D.pcm = NULL;
    OSK_LOGI("CTR audio close writes %u dropped %lu drained %u", D.writes, (unsigned long)dropped, D.drained);
    if (stats_ok)
        OSK_LOGI("CTR audio DSP frames %lu late %lu backlog %lu fifo_empty %lu load %.3f peak %.3f",
                 (unsigned long)st.frames, (unsigned long)st.late_frames, (unsigned long)st.max_backlog,
                 (unsigned long)st.fifo_empty, (double)st.load, (double)st.load_max);
}
