#include "app/ctr/buttons93.h"
#include "app/ctr/keycap93.h"

int button_page93;

u8 button_export93(const char *name) {
    /* pad56 + ui_swf.c:k_keys. Scaleform X means square, Y means triangle. */
    static const struct { const char *name; u8 key; } keys[]={
        {"PS3_A",KEY93_A},{"PS3_B",KEY93_B},{"PS3_X",KEY93_Y},{"PS3_Y",KEY93_X},
        {"PS3_LB",KEY93_L},{"PS3_RB",KEY93_R},{"L",KEY93_L},{"R",KEY93_R},
        {"PS3_LBRB",KEY93_PAIR},{"PS3_LTRT",KEY93_PAIR},
        /* Journal tab art uses trigger names for the L/R page keys. */
        {"PS3_LT",KEY93_L},{"PS3_RT",KEY93_R},
        {"PS3_Back",KEY93_SEL},{"PS3_Start",KEY93_START},
        {"PS3_LS",KEY93_PAD},{"PS3_RS",KEY93_C},
        {"Up",KEY93_UP},{"Down",KEY93_DOWN},{"Left",KEY93_LEFT},{"Right",KEY93_RIGHT},
        /* There are no clickable sticks on the New 3DS. */
        {"PS3_L3",KEY93_HIDE},{"PS3_R3",KEY93_HIDE}
    };
    OskUiScreen screen=M.cur<0?OSK_UI_NONE:k_menus[M.cur].screen;
    if (screen==OSK_UI_BOOK && !strcmp(name,"PS3_LS")) return KEY93_PAIR;
    if (screen==OSK_UI_INVENTORY && !strcmp(name,"PS3_RT")) return KEY93_SEL;
    /* START is consumed as Back before the map sees it. */
    if (screen==OSK_UI_MAP && !strcmp(name,"PS3_Start")) return KEY93_HIDE;
    for (unsigned i=0;i<OSK_ARRAY_COUNT(keys);i++)
        if (!strcmp(name,keys[i].name)) return keys[i].key;
    return 0;
}

/* 4x4 RGBA atlas, 32 KiB after image84 packs it to RGBA4. Keep a transparent
 * gutter around every key so bilinear filtering cannot sample its neighbour. */
static void buttons_upload93(void) {
    static const u8 letters[][7]={
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
        {17,17,10,4,10,17,17}, {17,17,10,4,4,4,4},
        {16,16,16,16,16,16,31}, {30,17,17,30,20,18,17},
        {14,17,17,17,17,17,14}, {15,16,16,16,16,16,15},
        {4,14,21,4,4,4,4}, {4,4,4,4,21,14,4},
        {0,4,8,31,8,4,0}, {0,4,2,31,2,4,0},
    };
    static const u32 small[][5]={
        {0x774777,0x444442,0x764642,0x144442,0x777772}, /* SELECT */
        {0x77767,0x42552,0x72762,0x12552,0x72552}      /* START */
    };
    u32 *pixels=calloc(128*128,sizeof *pixels);
    if (!pixels) return;
    for (int i=0;i<16;i++) {
        if (i==13 || i==15) continue;
        int w=i>=12?64:32;
        for (int y=1;y<31;y++) for (int x=1;x<w-1;x++) {
            if (i<4) {
                pixels[y*128+i*32+x]=keycap93("ABXY"[i],x-1,y-1,30);
                continue;
            }
            int dx=abs(2*x-w+1),dy=abs(2*y-31);
            int round=i<4 || i==6 || i==7;
            int d=round?dx*dx+dy*dy:(dx-w+32>dy?dx-w+32:dy);
            if (d>(round?900:29)) continue;
            int ink=d>(round?676:25);
            if (i<12) {
                if (x>=6 && x<26 && y>=5 && y<26)
                    ink|=(letters[i][(y-5)/3]>>(4-(x-6)/4))&1;
            } else if (y>=6 && y<26) {
                int n=i==12?23:19;
                int col=(x-4)*n/56;
                if (x>=4 && x<60) ink|=(small[i==14][(y-6)/4]>>(n-1-col))&1;
            }
            pixels[((i/4)*32+y)*128+(i%4)*32+x]=ink?0xff191512u:0xfff0f7ffu;
        }
    }
    SwfImage image={128,128,0,(const u8 *)pixels};
    button_page93=L.host.image(&image);
    free(pixels);
}
