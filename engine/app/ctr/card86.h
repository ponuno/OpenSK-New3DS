// Read the visible text fields of the running movie, before the top-screen
// transform. Positions refer to the 960x544 movie, never the device pixels.
static struct {
    char name[192],body[768],type[96],stats[3][64],values[3][48];
    char weight[32],gold[32];
    float first;
} card;
static void clear_card86(void) {
    memset(&card,0,sizeof card);
    card.first=285;
}
void ctr_field(const char *s,unsigned len,float x,float y,unsigned rgba) {
    if (!layout86 || !len || (rgba>>24)<48) return;
    if (y>480) {
        if (tab83==ITEMS83 && (rgba&255)>200 && x>715 && x<850) {
            char *out=x<780?card.weight:card.gold;
            snprintf(out,sizeof card.weight,"%.*s",(int)len,s);
        }
        return;
    }
    char *dst=NULL;
    size_t cap=0;
#define FIELD(f) do { dst=card.f; cap=sizeof card.f; } while (0)
    if (tab83==SKILLS83) {
        if (y>390 && len>8) FIELD(body);
        else if (y>330 && y<356 && x>310 && x<490) FIELD(name);
    } else if (tab83==MAP83) {
        if (y>75 && y<400) FIELD(name);
    } else {
        if ((tab83==MAGIC83?960-x:x)<390) {
            if (y>90) card.first=fminf(card.first,y);
            return;
        }
        if (y<330) FIELD(type);
        else if (y<365) FIELD(name);
        else if (tab83==MAGIC83) {
            if (len>strlen(card.body)) FIELD(body);
        }
        else if (y>390 || len>36) FIELD(body);
        else {
            int i=x<610?0:x<680?1:2;
            if ((rgba&255)>200) FIELD(values[i]);
            else FIELD(stats[i]);
        }
    }
#undef FIELD
    if (dst) snprintf(dst,cap,"%.*s",(int)len,s);
}
static void card86(void) {
    background88(tab83);
    const char *section=*card.type?card.type:title83(tab83);
    label83(64,9,192,gold83,section,true);
    for (int i=0;i<2;i++) {
        rect83(i?242:14,16,64,1,0x71706a);
        diamond83(i?239:81,16,3,gold83);
    }
    text86(38,32,244,white83,*card.name?card.name:tab83==MAP83?L93(tamriel):"",true,true);
    if (!plates88) rule83(68);
    if (tab83==MAP83) {
        for (int i=-27;i<=27;i++) {
            int r=abs(i),h=(27-r)/4;
            rect83(160+i,111-h,1,2*h+1,i<0?0x777e81:white83);
            rect83(160-h,111+i,2*h+1,1,i<0?gold83:0x777e81);
        }
        diamond83(160,111,14,0x959b99);
        label83(0,152,320,silver83,L93(drag),true);
    } else {
        // Keep the focus near the top for short lists and centre it when
        // previous entries scroll into view.
        float target=fminf(264,115+(280-card.first)*2.55f);
        focus86+=(target-focus86)*.3f;
        bool stats=false;
        for (int i=0;i<3;i++) if (*card.stats[i] || *card.values[i]) {
            stats=true;
            label83(4+i*105,84,102,silver83,card.stats[i],true);
            text86(4+i*105,102,102,white83,card.values[i],true,true);
        }
        wrap83(card.body,stats?130:88,stats?2:4);
        if (tab83==ITEMS83 && *card.weight && *card.gold) {
            char text[96];
            snprintf(text,sizeof text,L93(gold),card.weight,card.gold);
            label83(0,171,320,silver83,text,true);
        } else label83(0,171,320,silver83,L93(hand),true);
    }
    buttons86();
}
