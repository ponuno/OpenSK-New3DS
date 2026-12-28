#pragma once
#include "ui/ui.h"

/* Columns in the LE movie; combat and level_up use H/M/S. */
static const int skills95_av[]={1,0,2};
typedef struct {
    int skill,owned,ranks,open;
    u32 form;
    char name[96],required[96];
    f32 need;
} Skills95;
Skills95 skills95_view(void);
int skills95_ring_valid(void);
int skills95_question(void);
int skills95_refresh_pending(void);
int skills95_level(const OskUiContext *c,u32 pressed);
extern int skills95_column;

/* Touch changes focus only. A separate press is required to spend. */
static inline int skills95_hit(int x,int y) {
    return x>=4 && x<316 && y>=70 && y<194 ? (x-4)/104 : -1;
}
