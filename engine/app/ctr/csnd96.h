/* Solitude audio probe. Use one granted CSND channel for a short resident
 * UI sound. Never feed OSND's per-block IMA headers to a continuous decoder. */
#include "audio/audio_internal.h"
#include "audio/adpcm.h"

static struct {
    bool open, started;
    unsigned channel, bytes, rate, starts, completed;
    s16 *pcm;
} cs96;

static bool cs96_prepare(void) {
    u32 size=0;
    /* sound/fx/ui/ui_menu_prevnext.wav in the mounted sounds.osk */
    OskSoundHeader *h=osk_audio_load_blob(0x4770cc8b1523fcceULL,&size);
    if (!h) return false;
    if (size>=sizeof *h && osk_audio_header_valid(h,size) && h->channels==1 &&
        !h->flags && h->num_frames<=h->sample_rate/2) {
        unsigned blocks=(h->num_frames+h->block_frames-1)/h->block_frames;
        cs96.bytes=(h->num_frames*2+3)&~3u;
        cs96.rate=h->sample_rate;
        cs96.pcm=linearMemAlign(blocks*h->block_frames*2+4,128);
        if (cs96.pcm) {
            const u8 *src=(const u8 *)h+h->data_offset;
            for (unsigned i=0;i<blocks;i++)
                osk_ima_decode_block(src+i*h->block_bytes,h->block_bytes,cs96.pcm+i*h->block_frames);
            cs96.pcm[h->num_frames]=0;
        }
    }
    osk_audio_free_blob(h);
    if (!cs96.pcm) return false;
    Result r=csndInit();
    cs96.open=R_SUCCEEDED(r);
    u32 mask=cs96.open?csndChannels:0;
    OSK_LOGI("CTR96 CSND init %08lx mask %08lx channels %d",
             (unsigned long)r,(unsigned long)mask,__builtin_popcount(mask));
    if (!mask) return false;
    cs96.channel=__builtin_ctz(mask);
    return R_SUCCEEDED(CSND_FlushDataCache(cs96.pcm,cs96.bytes));
}

static bool cs96_tick(unsigned frame) {
    if (frame!=10 && frame!=11 && frame!=45) return true;
    Result play=0;
    if (frame==10)
        play=csndPlaySound(cs96.channel,SOUND_FORMAT_16BIT|SOUND_ONE_SHOT|SOUND_LINEAR_INTERP,
                           cs96.rate,.35f,0.f,cs96.pcm,NULL,cs96.bytes);
    u8 active=0;
    Result state=csndIsPlaying(cs96.channel,&active);
    OSK_LOGI("CTR96 CSND ch %u frame %u submit %08lx state %08lx playing %u",
             cs96.channel,frame,(unsigned long)play,(unsigned long)state,active);
    if (play || state) return false;
    if (frame!=45 && active && !cs96.started) {
        cs96.starts++;
        cs96.started=true;
    }
    if (frame==45) {
        if (cs96.started && !active) cs96.completed++;
        cs96.started=false;
    }
    return true;
}

static void cs96_close(void) {
    if (cs96.open) {
        if (csndChannels & BIT(cs96.channel)) {
            CSND_SetPlayState(cs96.channel,0);
            csndExecCmds(true);
        }
        csndExit();
    }
    if (cs96.pcm) linearFree(cs96.pcm);
    OSK_LOGI("CTR96 CSND observed starts %u stops %u",cs96.starts,cs96.completed);
    memset(&cs96,0,sizeof cs96);
}
