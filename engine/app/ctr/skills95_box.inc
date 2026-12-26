/* Included in the CTR build copy of ui_box.c, after the queue definition. */
#include "app/ctr/skills95_core.h"
int skills95_first(OskUiBoxFn fn) {
    return B.n && B.q[0].fn==fn && B.q[0].n==2;
}

int skills95_column=1;
int skills95_level(const OskUiContext *c,u32 pressed) {
    if (pressed&OSK_BTN_CIRCLE) return 1;
    if (pressed&OSK_BTN_LEFT) {
        if (skills95_column>0) skills95_column--;
    } else if (pressed&OSK_BTN_RIGHT) {
        if (skills95_column<2) skills95_column++;
    } else if ((pressed&OSK_BTN_CROSS) && c->level_up(skills95_av[skills95_column]))
        skills95_column=1;
    return 1;
}
