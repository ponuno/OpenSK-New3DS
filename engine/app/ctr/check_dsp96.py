"""Exercise the CTR PCM staging ring without a console (Linux/WSL, gcc)."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / "engine/platform/ctr/device_ctr.c").read_text()
body = source[source.index("#define CTR_AUDIO_CHANNEL"):source.index("/* APT suspends")]
test = r"""
#include <assert.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <osk/audio.h>
typedef struct { s16 *data_pcm16; unsigned nsamples, status; } ndspWaveBuf;
enum { NDSP_WBUF_FREE, NDSP_WBUF_DONE, QUEUED };
#define DSP_FlushDataCache(ptr,len) ((void)0)
static void ndspChnWaveBufAdd(unsigned id, ndspWaveBuf *w) {
    assert(id && id < 24 && w->status != QUEUED && w->nsamples && w->nsamples <= 352);
    w->status = QUEUED;
}
""" + body + r"""
#include "audio/mixer.c"
void osk_sem_signal(OskSemaphore *s, u32 count) { abort(); }
static void check_voice(void) {
    static OskAudio a;
    static const u8 block[OSK_SOUND_BLOCK_BYTES]={0xe8,0x03};
    OskMixVoice *v=&a.mix[0];
    *v=(OskMixVoice){.state=VOICE_PLAY,.category=OSK_SCAT_VOICE,.rate=22050,
        .pitch=1,.channels=1,.lpf=1,.lpf_cur=1,.fade=1,.fade_target=1,
        .gl=16384,.gr=16384,.tl=16384,.tr=16384,.loop=1,
        .data=block,.block=NO_BLOCK,.block_bytes=sizeof block,
        .block_frames=OSK_SOUND_BLOCK_FRAMES,.end=OSK_SOUND_BLOCK_FRAMES,
        .reverb_send_pct=30};
    set_step(v);
    for (unsigned tick=0;tick<100;tick++) {
        unsigned hardware=tick%4==0;
        a.reverb_mix.wet=tick%4==1?.25f:0;
        v->lpf_cur=v->lpf=tick%4==2?.5f:1;
        v->pitch=tick%4==3?.9f:1;
        set_step(v);
        u64 pos=v->phase+512*v->step;
        unsigned next=(v->frame+v->end-v->ncarry+(pos>>32))%v->end;
        a.acc[0][100]=a.acc_dry[0][100]=0;
        mix_voice(&a,0,512);
        assert(v->phase==(u32)pos && (v->frame+v->end-v->ncarry)%v->end==next);
        assert(dsp.active==hardware && atomic_load(&a.level[0])>=999);
        assert((a.acc[0][100]+a.acc_dry[0][100]==0)==hardware);
        for (unsigned i=0;i<LANES;i++) dsp.lane[i].frames=0;
        dsp.active=0;
    }
}
int main(void) {
    s16 left[PCM_STRIDE], right[PCM_STRIDE];
    for (unsigned i=0;i<PCM_STRIDE;i++) { left[i]=-32768; right[i]=32767; }
    D.grain=512;
    assert(!ctr_dsp_voice(0,0,22050,left,right,235,512,0,0,0,0));
    dsp.pcm=calloc(1,4*PCM_STRIDE*(LANES*SLOTS+1));
    assert(dsp.pcm);
    check_voice();
    assert(!ctr_dsp_voice(0,0,8000,left,right,85,512,0,0,0,0));
    assert(!ctr_dsp_voice(0,0,22050,left,right,0,512,0,0,0,0));
    assert(!ctr_dsp_voice(0,0,22050,left,right,353,512,0,0,0,0));
    for (unsigned tick=0;tick<6000;tick++) {
        for (unsigned i=0;i<LANES;i++) {
            unsigned n=((tick%15+1)*512*rates[i])/48000-((tick%15)*512*rates[i])/48000;
            if (tick%17==16) continue;
            assert(ctr_dsp_voice(i,0,rates[i],left,right,n,512,0,32767,32767,0));
        }
        if (dsp.active) assert(!ctr_dsp_voice(16,0,22050,left,right,235,512,0,0,0,0));
        for (unsigned i=0;i<LANES;i++) {
            DspLane *lane=&dsp.lane[i];
            for (unsigned j=0;j<CTR_AUDIO_BUFFERS;j++)
                if (lane->wave[j].status==QUEUED) assert(lane->wave[j].data_pcm16!=lane_pcm(i));
            for (int j=0;j<(int)lane->frames;j++) {
                assert(abs(lane_pcm(i)[2*j]+32767*j/(int)lane->frames)<=1);
                assert(abs(lane_pcm(i)[2*j+1]-32767*((int)lane->frames-j)/(int)lane->frames)<=2);
            }
            if (tick>=CTR_AUDIO_BUFFERS) lane->wave[D.next].status=NDSP_WBUF_DONE;
        }
        assert(lanes_ready());
        submit_lanes((D.next+CTR_AUDIO_BUFFERS-1)%CTR_AUDIO_BUFFERS);
        assert(!lanes_ready());
        for (unsigned i=0;i<LANES;i++) assert(abs(dsp.lane[i].debt)<=96000);
        D.next=(D.next+1)%CTR_AUDIO_BUFFERS;
        D.writes++;
    }
    assert(dsp.peak==LANES && !dsp.drained);
    free(dsp.pcm);
}
"""
with tempfile.TemporaryDirectory() as temp:
    exe = str(Path(temp) / "dsp96")
    subprocess.run(["gcc", "-std=gnu11", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-DOSK_CTR=1", "-ffunction-sections", "-Wl,--gc-sections", "-Iengine",
                    "-Ishared/include", "-x", "c", "-", "engine/audio/mix.c",
                    "engine/audio/stream_ring.c", "-lm", "-o", exe], cwd=root,
                   input=test, text=True, check=True)
    subprocess.run([exe], check=True)
    print("DSP staging, gain, timing, capacity and fallback: PASS")
