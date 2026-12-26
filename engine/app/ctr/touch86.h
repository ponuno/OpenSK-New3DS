// The arrows step through the active list. Swiping across the card changes
// columns; the map surface instead acts as a relative touchpad.
static float map_drag93[2];
static void touch86(touchPosition p,u32 *held,u32 *down) {
    map_drag93[0]=map_drag93[1]=0;
    static int drag,x,y;
    static u32 key;
    if (!(*held&KEY_TOUCH)) { drag=key=0; return; }
    if (*down&KEY_TOUCH) {
        x=p.px; y=p.py; key=0;
        if (y>=196) {
            if (x<96) key=KEY_B;
            else if (x<212) key=KEY_A;
            else key=tab83==SKILLS83?KEY_ZL:KEY_X;
        } else if (y<75 && (x<48 || x>=272)) {
            bool prev=x<48;
            key=tab83==MAP83?(prev?KEY_L:KEY_R):tab83==SKILLS83?
                (prev?KEY_DLEFT:KEY_DRIGHT):(prev?KEY_DUP:KEY_DDOWN);
        }
        drag=!key;
        *down|=key;
    }
    *held|=key;
    if (!drag) return;
    int dx=(int)p.px-x,dy=(int)p.py-y;
    if (tab83==MAP83) {
        /* A drag moves the land under the stylus. Preserve slow, precise
           drags and allow a fast swipe to cross several marker spacings. */
        map_drag93[0]=fmaxf(-3.f,fminf(3.f,-dx*.12f));
        map_drag93[1]=fmaxf(-3.f,fminf(3.f,dy*.12f));
        x=p.px; y=p.py;
    } else if (abs(dx)>32 || abs(dy)>32) {
        u32 k=abs(dx)>abs(dy)?(dx<0?KEY_DRIGHT:KEY_DLEFT):(dy<0?KEY_DDOWN:KEY_DUP);
        *held|=k; *down|=k;
        drag=0;
    }
}
static void buttons86(void) {
    if (!plates88) rect83(14,197,292,1,0x596062);
    for (int i=0;i<2;i++) {
        int x=i?212:96;
        diamond83(x,218,3,0x858784);
        if (tab83==MAP83) {
            rect83(i?289:17,43,14,2,white83);
            if (i) rect83(295,37,2,14,white83);
        } else for (int j=-7;j<=7;j++) {
            rect83(i?299-abs(j):19+abs(j),44+j,2,1,silver83);
        }
    }
    pad_button93(2,92,L93(pad_back));
    pad_button93(98,112,L93(pad_select));
    pad_button93(214,104,tab83==SKILLS83?L93(close):tab83==MAP83?L93(center):L93(fav));
}
