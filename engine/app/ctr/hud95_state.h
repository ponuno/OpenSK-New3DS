#pragma once
#include "hud/hud.h"

/* Owned by app.ctr.c. No pointers into combat_frame's stack or translated text buffers. */
typedef struct Hud95 {
    int visible, sneak, enemy, ammo, charged, hurting;
    float yaw, detection, hp, charge, shout, damage, magic, stamina, warning;
    float last_health, label_time;
    u32 ref, marker_n, float_n;
    OskHudMarker markers[OSK_HUD_MAX_MARKERS];
    OskHudFloat targets[8];
    char name[OSK_HUD_TEXT_LEN], label[64], arrows[OSK_HUD_TEXT_LEN];
    char note[256], message[256];
} Hud95;
const Hud95 *ctr95_hud(void);
struct OskQuestTarget;
u32 ctr95_radar_targets(const struct OskQuestTarget **out);
