#pragma once

/* Called only by the game thread. The dispatch joins before returning. */
void ctr_anim148_init(int automated);
int ctr_anim148_ready(void);
void ctr_anim148_run(void (*job)(void *),void *base,unsigned stride,unsigned count);
void ctr_anim148_stop(void);
void ctr_geometry149_start(void (*job)(void *),void *arg);
void ctr_geometry149_join(void);
