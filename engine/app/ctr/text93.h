/* Top-screen SWF coordinates, before movie84 converts to clip space. */
#ifndef OSK_CTR_TEXT93_H
#define OSK_CTR_TEXT93_H

static float talk_zoom93,talk_anchor93;

/* Once before the dialogue draw. The overlay runs with OSK_UI_NONE.
 * Use the movie's measured longest line (including its own wrapping), not
 * the number of characters. DialogueMenu_mc units are 0.75 movie pixels. */
static void text93_dialogue(void) {
    talk_zoom93=1.f;
    talk_anchor93=480.f;
    if (!ui_swf.p || ui_swf.menu!=&swf_menu_talk || !ui_swf.ctx || !ui_swf.ctx->talk) return;
    /* Speaker and choices already have a dedicated touch screen. */
    swfm_setb(swf_path(ui_swf.p,"DialogueMenu_mc.SpeakerName"),"_visible",0);
    swfm_setb(swf_path(ui_swf.p,"DialogueMenu_mc.TopicListHolder"),"_visible",0);
    talk_anchor93=484.f;
    float line=.75f*(float)swfm_getn("DialogueMenu_mc.SubtitleText.textWidth");
    if (line>=0) talk_zoom93=fmaxf(1.f,fminf(1.35f,460.f/(line*.5f+16.f)));
}

/* Apply after the existing tab layout, to the complete quad (including
 * panel, selection and shadows). Passing the original as out is safe when
 * the caller already made a writable copy. */
static const SwfQuad *text93_quad(const SwfQuad *q,SwfQuad *out,bool glyph) {
    const bool talk=ui_swf.menu==&swf_menu_talk;
    if (!layout86 && !talk) return q;
    float zoom=1.f,x=0.f,y=0.f;
    if (talk) {
        zoom=talk_zoom93;
        x=talk_anchor93*(1.f-zoom);
        y=500.f*(1.f-zoom);
    } else if (ui_swf.menu==&swf_menu_favs) {
        /* A 250-wide plate, seven rows at y=331..479 around the selection.
         * Centre that window, leaving a margin for the scrolling ends. */
        zoom=3.2f;
        x=480.f-125.f*zoom;
        y=272.f-405.f*zoom;
    }
    /* The inventory and spell lists already lift their faded rows in
     * movie84. Preserve the two black shadow passes and selection contrast. */
    unsigned a=q->rgba>>24;
    bool lift=glyph && (q->rgba&0xffffff) && a<255 &&
              (talk || (tab83!=ITEMS83 && tab83!=MAGIC83));
    if (zoom==1.f && !lift) return q;
    *out=*q;
    if (lift) {
        a+=a*(255-a)*3/1024;
        out->rgba=(q->rgba&0xffffff)|(a<<24);
    }
    if (zoom!=1.f) for (int i=0;i<4;i++) {
        out->x[i]=q->x[i]*zoom+x;
        out->y[i]=q->y[i]*zoom+y;
    }
    return out;
}

#endif
