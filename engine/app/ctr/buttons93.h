/* Clip.picture: 0 = ordinary clip, 1 = local map, 2+ = CTR button.
 * The SWF export table contains multiple copies from imported libraries.
 * Tag each instance at placement, keeping its children for AS2 measurement. */
#pragma once
enum {
    KEY93_A=2, KEY93_B, KEY93_X, KEY93_Y, KEY93_L, KEY93_R, KEY93_PAD, KEY93_C,
    KEY93_UP, KEY93_DOWN, KEY93_LEFT, KEY93_RIGHT, KEY93_SEL, KEY93_START,
    KEY93_PAIR, KEY93_HIDE
};
enum { BUTTON_IMAGE93=-3 };
extern int button_page93;
u8 button_export93(const char *name);
