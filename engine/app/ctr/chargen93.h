#pragma once
/* Include after play_tick. The bottom panel owns input until commit/cancel.
 * Keep edits local: setting a look also changes racial powers and skills. */
static bool chargen93_tick(void) {
    return aptMainLoop() && play_tick((OskInput){0});
}
#include "chargen93_core.h"

static const char *chargen93_keyboard(Chargen93 *c) {
    SwkbdState k;
    char name[4*OSK_CG_NAME_LEN]={0};
    swkbdInit(&k,SWKBD_TYPE_NORMAL,2,OSK_CG_NAME_LEN-1);
    swkbdSetHintText(&k,L93(name_hint));
    swkbdSetInitialText(&k,c->look.name);
    swkbdSetValidation(&k,SWKBD_NOTEMPTY_NOTBLANK,0,0);
    C3D_FrameSync();
    SwkbdButton button=swkbdInputText(&k,name,sizeof name);
    hidScanInput();
    if (button==SWKBD_BUTTON_NONE) return L93(keyboard);
    if (button!=SWKBD_BUTTON_CONFIRM) return NULL;
    return chargen93_name(c,name)?NULL:L93(name_length);
}

extern int ctr95_preview(const OskCgLook *);
enum { CG95_HAIR=OSK_CG_CAT_COUNT, CG95_TABS, CG95_ROWS=4 };
typedef struct {
    Chargen93 c;
    int tab,row,count,ids[OSK_CG_S_COUNT],drag;
    float angle,zoom;
    bool confirm;
} Editor95;

static void cg95_list(Editor95 *e) {
    e->count=0;
    if (!e->tab) e->ids[e->count++]=-1;
    for (int i=0;i<OSK_CG_S_COUNT;i++) {
        OskCgSlider s;
        osk_cg_slider_info(&e->c.look,i,&s);
        int tab=i>=OSK_CG_S_HAIR && i<=OSK_CG_S_FACIAL_HAIR_COLOR?CG95_HAIR:s.category;
        if (s.kind && s.max>s.min && tab==e->tab) e->ids[e->count++]=i;
    }
    if (e->row>=e->count) e->row=e->count?e->count-1:0;
}

static int cg95_info(Editor95 *e,int id,OskCgSlider *s) {
    if (id<0) {
        *s=(OskCgSlider){.min=0,.max=osk_cg_race_count()-1,.step=1};
        return osk_cg_race_find(e->c.look.race);
    }
    osk_cg_slider_info(&e->c.look,id,s);
    return e->c.look.v[id];
}

static bool cg95_set(Editor95 *e,int delta,int px) {
    int id=e->ids[e->row];
    OskCgSlider s;
    int old=cg95_info(e,id,&s),n=(s.max-s.min)/s.step;
    int v=px>=0?s.min+((px-36)*n+124)/248*s.step:old+delta*s.step;
    if (v<s.min) v=s.min;
    if (v>s.max) v=s.max;
    if (v==old) return false;
    if (id<0) osk_cg_look_default(&e->c.look,v,e->c.look.female);
    else if (!osk_cg_look_set(&e->c.look,id,v)) return false;
    cg95_list(e);
    return true;
}

static void cg95_draw(Editor95 *e,const char *notice) {
    OskCgLook *l=&e->c.look;
    background88(JOURNAL83);
    if (e->confirm) {
        text86(4,16,312,gold83,L93(character),true,true);
        rule83(49);
        text86(6,66,308,white83,l->name,true,true);
        label83(6,98,308,silver83,saves93_race_name(l->race),true);
        label83(6,120,308,silver83,l->female?L93(female):L93(male),true);
        label83(6,161,308,gold83,notice?notice:L93(new_hint),true);
        pad_button93(4,154,L93(cancel));
        pad_button93(162,154,L93(apply));
        show83(NULL);
        return;
    }
    int first=e->row/CG95_ROWS*CG95_ROWS;
    const char *title=osk_cg_label(e->tab==CG95_HAIR?OSK_CG_S_HAIR:OSK_CG_LABEL_CAT+e->tab);
    char text[128];
    snprintf(text,sizeof text,"%s  %d/%d",title,first/CG95_ROWS+1,(e->count+3)/4);
    label83(0,8,45,silver83,"L  <",true);
    text86(45,3,230,gold83,text,true,true);
    label83(275,8,45,silver83,">  R",true);
    rule83(30);
    for (int i=first;i<first+CG95_ROWS && i<e->count;i++) {
        int y=35+35*(i-first),id=e->ids[i];
        OskCgSlider s;
        int value=cg95_info(e,id,&s);
        bool focus=i==e->row;
        rect83(6,y,308,33,focus?0x30414d:0x111d26);
        label83(8,y+8,26,silver83,"<",true);
        label83(286,y+8,26,silver83,">",true);
        const char *name=id<0?L93(race):osk_cg_label(id);
        text[0]=0;
        if (id<0) snprintf(text,sizeof text,"%s",saves93_race_name(l->race));
        else if (s.kind==OSK_CG_SK_LIST) osk_cg_slider_value_text(l,id,text,sizeof text);
        if (!text[0]) snprintf(text,sizeof text,"%d",value);
        label83(36,y+1,158,focus?gold83:white83,name,false);
        label83(194,y+1,92,white83,text,true);
        int dx=248*(value-s.min)/(s.max-s.min);
        rect83(36,y+24,248,1,silver83);
        rect83(36,y+23,dx,2,focus?gold83:silver83);
        diamond83(36+dx,y+24,5,white83);
        diamond83(36+dx,y+24,3,gold83);
    }
    if (e->count>CG95_ROWS) {
        label83(0,177,35,gold83,"<",true);
        label83(285,177,35,gold83,">",true);
    }
    label83(35,177,250,silver83,notice?notice:L93(rotate),true);
    snprintf(text,sizeof text,"X  %s",l->name);
    pad_button93(4,116,text);
    pad_button93(122,78,"Y  +/-");
    snprintf(text,sizeof text,"START  %s",L93(done));
    pad_button93(202,114,text);
    show83(NULL);
}

static void cg95_camera(const Editor95 *e,float heading) {
    int r=osk_cg_race_find(e->c.look.race);
    float scale=osk_cg_race(r)->sex[e->c.look.female].height;
    float h=heading+e->angle,dist=(168.f-117.f*e->zoom)*scale;
    float eye[]={scene->player_pos[0]+sinf(h)*dist,scene->player_pos[1]+cosf(h)*dist,
                 scene->player_pos[2]+(77.f+42.f*e->zoom)*scale};
    osk_app_set_camera(eye,h+3.14159265f,-.06f);
}

static bool cg95_build(Editor95 *e) {
    for (int i=0;i<30 && !osk_cg_prefetch(&e->c.look);i++)
        if (!chargen93_tick()) return false;
    C3D_FrameSync();
    return ctr95_preview(&e->c.look)!=0;
}

static bool chargen93_run(int probe) {
    Editor95 editor={.zoom=.9f,.drag=-1},*e=&editor;
    if (!chargen93_begin(&e->c)) return false;
    cg95_list(e);
    int paused=osk_app_is_paused();
    osk_app_pause(1);
    osk_app_race_menu_camera(1);
    bool ok=chargen93_tick(),commit=false;
    float heading=ok?atan2f(scene->view.view[8],scene->view.view[9]):0;
    const char *notice=NULL;
    bool dirty=true,pending=true;
    unsigned repeat=0,frame=0,parts=dyn_body_parts;
    bool captured=false;
    while (ok && aptMainLoop()) {
        if (dirty) cg95_draw(e,notice);
        dirty=false;
        hidScanInput();
        u32 k=hidKeysDown(),held=hidKeysHeld();
        touchPosition p={0};
        if (probe==4) {
            k=held=0;
            if (++frame==20) {
                show83("sdmc:/helgen95.raw");
                captured=land_capture("sdmc:/helgen95.bgr");
                k=KEY_START;
            }
            if (frame==22) k=KEY_A;
            if (frame>25) { ok=false; break; }
        } else if (probe) {
            k=held=0;
            frame++;
            if (frame==10) {
                show83("sdmc:/editor95.raw");
                captured=land_capture(probe==3?"sdmc:/editor95-3p.bgr":"sdmc:/editor95.bgr") && preview_face95;
                k=KEY_R;
            }
            if (frame==12) {
                k=held=KEY_TOUCH;
                p=(touchPosition){.px=220,.py=94};
            }
            if (frame==15 || frame==16) k=KEY_R;
            if (frame==18) k=KEY_DRIGHT;
            if (frame==28) {
                show83("sdmc:/face95.raw");
                captured=land_capture(probe==3?"sdmc:/face95-3p.bgr":"sdmc:/face95.bgr") && captured && preview_face95;
                k=KEY_START;
            }
            if (frame>=30) k=KEY_B;
            if (frame>34) { ok=false; break; }
        }
        const u32 arrows=held&(KEY_DUP|KEY_DDOWN|KEY_DLEFT|KEY_DRIGHT);
        if (arrows) {
            if (++repeat>12 && repeat%3==0) k|=arrows;
        } else repeat=0;
        if (k) { notice=NULL; dirty=true; }
        if (e->confirm) {
            if (k&KEY_TOUCH) {
                touchPosition t; hidTouchRead(&t);
                if (t.py>=199) k|=t.px<160?KEY_B:KEY_A;
                else if (t.py>50) k|=KEY_X;
            }
            if (k&KEY_B) e->confirm=false;
            else if (k&KEY_X) notice=chargen93_keyboard(&e->c);
            else if (k&(KEY_START|KEY_A)) { commit=true; break; }
            pace_30();
            continue;
        }
        if (held&KEY_TOUCH) { if (!probe) hidTouchRead(&p); }
        else e->drag=-1;
        if (k&KEY_TOUCH) {
            if (p.py<33) k|=p.px<160?KEY_L:KEY_R;
            else if (p.py>=199) k|=p.px<120?KEY_X:p.px<201?KEY_Y:KEY_START;
            else if (p.py>=175 && p.py<199 && e->count>CG95_ROWS) {
                int pages=(e->count+CG95_ROWS-1)/CG95_ROWS;
                e->row=((e->row/CG95_ROWS+pages+(p.px<160?-1:1))%pages)*CG95_ROWS;
            }
            else if (p.py>=35 && p.py<175) {
                int row=e->row/4*4+(p.py-35)/35;
                if (row<e->count) {
                    e->row=row;
                    if (p.px<36 || p.px>284) k|=p.px<36?KEY_DLEFT:KEY_DRIGHT;
                    else if ((p.py-35)%35>=15) e->drag=row;
                }
            }
        }
        if ((k&KEY_B) && !e->c.new_game) break;
        if (k&KEY_START) { e->confirm=true; e->drag=-1; continue; }
        if (k&KEY_X) notice=chargen93_keyboard(&e->c);
        if (k&KEY_Y) e->zoom=e->zoom>.5f?0:1;
        if (k&(KEY_L|KEY_R)) {
            e->row=0; e->drag=-1;
            do {
                e->tab=(e->tab+CG95_TABS+(k&KEY_L?-1:1))%CG95_TABS;
                cg95_list(e);
            } while (!e->count);
        } else if (k&(KEY_DUP|KEY_DDOWN)) {
            e->row=(e->row+e->count+(k&KEY_DUP?-1:1))%e->count;
        } else if (e->drag>=0) {
            if (cg95_set(e,0,p.px)) dirty=pending=true;
        } else if (k&(KEY_DLEFT|KEY_DRIGHT|KEY_A)) {
            pending|=cg95_set(e,k&KEY_DLEFT?-1:1,-1);
        }
        circlePosition look;
        hidCstickRead(&look);
        float x=0,y=0;
        stick56(look,&x,&y);
        if (probe) { x=frame>17?.45f:0; y=0; }
        e->angle+=x*.11f;
        e->zoom=fmaxf(0,fminf(1,e->zoom+y*.05f));
        if (pending && e->drag<0) {
            if (!cg95_build(e)) { ok=false; break; }
            pending=false;
        }
        cg95_camera(e,heading);
        ok=chargen93_tick();
    }
    C3D_FrameSync();
    ctr95_preview(NULL);
    if (commit) {
        cg95_draw(e,L93(applying));
        ok=chargen93_apply(&e->c);
    } else osk_cg_prefetch_end();
    osk_app_race_menu_camera(0);
    osk_app_race_menu_closed();
    osk_app_refresh_body();
    osk_app_pause(paused);
    if (probe==4) ok=ok && captured && commit && e->c.new_game;
    else if (probe) {
        ok=ok && captured && dyn_body_parts>parts && e->angle>.2f && e->tab==OSK_CG_CAT_FACE &&
           e->c.look.v[OSK_CG_S_WEIGHT]==75 && !commit;
        OSK_LOGI("CTR95 editor %s from %dP tab %d weight %d angle %.2f body %u",ok?"PASS":"FAIL",
                 probe,e->tab,e->c.look.v[OSK_CG_S_WEIGHT],e->angle,dyn_body_parts-parts);
    }
    home83(osk_dialogue_view());
    show83(NULL);
    return ok;
}
static bool cg95_probe(void) {
    /* A restored slot may still be streaming terrain and showing LSCR. */
    for (int i=0;i<600 && (loading93 || osk_app_ground_pending() ||
         scene->transition!=OSK_APP_TRANSITION_NONE);i++)
        if (!chargen93_tick()) return false;
    if (loading93 || osk_app_ground_pending() || scene->transition!=OSK_APP_TRANSITION_NONE) return false;
    if (!chargen93_test()) return false;
    OskCgLook original=*osk_app_player_look();
    int paused=osk_app_is_paused();
    osk_app_pause(1);
    bool ok=true;
    for (int person=1;person<=3;person+=2) {
        osk_app_test_view(person);
        if (!chargen93_tick()) { ok=false; break; }
        OSK_LOGI("CTR95 entering %dP fp %u eye %.1f %.1f %.1f",person,(unsigned)scene->fp_count,
                 scene->view.cam_pos[0]-scene->player_pos[0],scene->view.cam_pos[1]-scene->player_pos[1],
                 scene->view.cam_pos[2]-scene->player_pos[2]);
        osk_app_request_race_menu(0);
        if (!chargen93_run(person) || !osk_app_player_look() ||
            memcmp(&original,osk_app_player_look(),sizeof original)) { ok=false; break; }
    }
    osk_app_pause(paused);
    return ok;
}
