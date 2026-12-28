#pragma once
#include <3ds.h>

// Set before starting workers. Only the game thread updates the counters.
typedef struct { u64 lock,sem,sleep,write; } CtrWaitTicks;
extern CtrWaitTicks ctr_wait;
extern void *ctr_game_tls;
extern bool ctr_mixer3_requested;
extern bool ctr_profile147;
void ctr_report147(void);
static inline void ctr_account(u64 *counter,u64 start) {
    if (getThreadLocalStorage()==ctr_game_tls) *counter+=svcGetSystemTick()-start;
}
