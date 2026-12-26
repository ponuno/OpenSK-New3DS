/* CTR audio output device: stereo 48 kHz PCM16 mixed by engine/audio, played through
 * libctru ndsp and the embedded OpenDSP firmware.  OpenDSP replaces the dumped DSP
 * image, so a retail console needs no dspfirm.cdc.  One ndsp channel carries the
 * finished stereo mix; the mixer waits for a slot in the linear PCM ring. */
#include "audio/device.h"
#include "audio/audio.h"
#include "core/log.h"

#include <3ds.h>
#include <opendsp.h>
#include <stdatomic.h>
#include <string.h>

#define CTR_AUDIO_CHANNEL 0
#define CTR_AUDIO_BUFFERS 3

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
    D.next = 0;
    D.writes = 0;
    D.drained = 0;
    D.dropped0 = ndspGetDroppedFrames();
    D.open = true;
    ndspChnSetPaused(CTR_AUDIO_CHANNEL, false);
    OSK_LOGI("CTR audio OpenDSP fw %04x caps %08lx mailbox %d, %u Hz stereo PCM16, grain %u x %u",
             (unsigned)fw, (unsigned long)caps, !!(caps & OPENDSP_CAP_FIRMWARE),
             48000u, (unsigned)grain, (unsigned)CTR_AUDIO_BUFFERS);
    return 0;
}

int osk_audio_device_write(const s16 *buf)
{
    if (!D.open || !D.pcm || !buf) return -1;
    ndspWaveBuf *w = &D.wave[D.next];
    u32 spins = 0;
    for (;;) {
        unsigned state = atomic_load(&power_state);
        if ((state & 4u) || aptShouldClose()) {
            svcSleepThread(5000000);
            return 0; /* let the mixer observe quit without reopening ndsp */
        }
        if (state) {
            spins = 0;
            svcSleepThread(5000000);
            continue;
        }
        if (w->status == NDSP_WBUF_FREE || w->status == NDSP_WBUF_DONE) break;
        if (++spins > 2000u) {
            OSK_LOGW("CTR audio: wave buffer stuck in status %u", (unsigned)w->status);
            return -1;
        }
        svcSleepThread(1000000);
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
    ndspChnWaveBufAdd(CTR_AUDIO_CHANNEL, w);
    D.next = (D.next + 1u) % CTR_AUDIO_BUFFERS;
    D.writes++;
    return 0;
}

void osk_audio_device_close(void)
{
    if (!D.open) return;
    ndspChnSetPaused(CTR_AUDIO_CHANNEL, true);
    ndspChnWaveBufClear(CTR_AUDIO_CHANNEL);
    opendspStats st;
    memset(&st, 0, sizeof st);
    st.struct_size = sizeof st;
    const bool stats_ok = !atomic_load(&power_state) && dspIsComponentLoaded() &&
                          R_SUCCEEDED(opendspGetStats(&st, true));
    const u32 dropped = ndspGetDroppedFrames() - D.dropped0;
    D.open = false;
    opendspExit();
    if (D.pcm) linearFree(D.pcm);
    D.pcm = NULL;
    OSK_LOGI("CTR audio close writes %u dropped %lu drained %u", D.writes, (unsigned long)dropped, D.drained);
    if (stats_ok)
        OSK_LOGI("CTR audio DSP frames %lu late %lu backlog %lu fifo_empty %lu load %.3f peak %.3f",
                 (unsigned long)st.frames, (unsigned long)st.late_frames, (unsigned long)st.max_backlog,
                 (unsigned long)st.fifo_empty, (double)st.load, (double)st.load_max);
}
