/* PRIVATE: audio output device (48 kHz stereo s16), implemented per platform. */
#ifndef OSK_AUDIO_DEVICE_H
#define OSK_AUDIO_DEVICE_H

#include <osk/types.h>

/* `grain` frames per write. Returns 0 on success, a negative platform error otherwise. */
int osk_audio_device_open(u32 grain);
/* Blocks until the previously queued buffer has started playing. `buf` must stay valid until the
 * next-but-one write returns. Returns negative on error. */
int osk_audio_device_write(const s16 *buf);
void osk_audio_device_close(void);

#ifdef OSK_CTR
#include <stdbool.h>
/* Source-rate stereo channels, staged by the mixer before device_write. */
extern bool ctr_dsp_enabled;
bool ctr_dsp_voice(u32 slot, u32 category, u32 rate, const s16 *left, const s16 *right,
                   u32 count, u32 frames, s32 l0, s32 l1, s32 r0, s32 r1);
#endif

#endif
