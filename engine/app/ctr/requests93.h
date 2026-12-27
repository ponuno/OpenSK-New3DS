#include "ui/ui_data.h"
#include "inventory/inventory.h"
#include "app/app_skills.h"
#include "chargen/chargen.h"

extern const char *ctr_box93(const char **,const char **,int *,int *);
static unsigned box_page93;
static void box_panel93(void) {
    const char *title,*label;
    int index,count;
    const char *text=ctr_box93(&title,&label,&index,&count);
    if (!text) return;
    const char *p=text;
    unsigned page=0;
    while (page<box_page93) {
        const char *next=wrap83(p,-200,8);
        if (!*next || next==p) break;
        p=next; page++;
    }
    box_page93=page;
    background88(JOURNAL83);
    label83(5,7,310,gold83,*title?title:L93(message),true);
    rule83(29);
    const char *more=wrap83(p,36,8);
    rule83(182);
    char choice[96];
    snprintf(choice,sizeof choice,"A   %s   %d/%d",label,index+1,count);
    label83(4,190,312,gold83,choice,true);
    label83(0,216,320,silver83,page || *more ?
        (count>1?L93(scroll_choice):L93(scroll)):
        count>1?L93(choice):L93(continue),true);
}

extern f32 osk_ui_wait_fade(void);
static bool sleeping93;

static void rest93(int sleep) {
    const char *why=osk_app_no_rest(sleep);
    if (why) { osk_app_message(why); return; }
    if (!osk_ui_swf_has(OSK_UI_WAIT)) { osk_app_message(L93(no_rest)); return; }
    sleeping93=sleep!=0;
    osk_ui_open_wait(sleep);
}

/* The movie owns the slider, selection and hand. Touch emits the same
 * button edges as the pad; holding a direction must not toggle a slot. */
static void request_pad93(touchPosition touch,u32 *held,u32 *down) {
    bool wait=osk_ui_screen()==OSK_UI_WAIT;
    bool fav=osk_ui_screen()==OSK_UI_FAVORITES;
    if (fav) *held&=~(KEY_DLEFT|KEY_DRIGHT);
    if (!(*down&KEY_TOUCH)) return;
    bool left=touch.px<160;
    if (touch.py>=190) {
        *down|=left?KEY_B:osk_ui_screen()==OSK_UI_LOCK?0:KEY_A;
    } else if ((wait || fav) && touch.py>=66) {
        if (touch.py<106) *down|=wait?(left?KEY_DLEFT:KEY_DRIGHT):(left?KEY_DUP:KEY_DDOWN);
        else if (touch.py<146) *down|=left?KEY_L:KEY_R;
        else if (fav) *down|=left?KEY_DLEFT:KEY_DRIGHT;
    }
}

static void extra_panel93(bool wait) {
    bool running=wait && osk_ui_wait_fade()>0.f;
    background88(JOURNAL83);
    label83(0,8,320,gold83,wait?(sleeping93?L93(sleep):L93(wait)):L93(favorites),true);
    rule83(31);
    char info[96];
    if (wait) {
        /* scene is the last world frame, frozen for the whole menu. */
        f32 days=osk_app_game_days();
        int minutes=(int)lroundf((days-floorf(days))*1440.f)%1440;
        double h=ui_swf.p?swfm_getn("SleepWaitMenu_mc.HoursSlider.value"):0;
        if (running || !(h>=1 && h<=24))
            snprintf(info,sizeof info,"%02d:%02d",minutes/60,minutes%60);
        else snprintf(info,sizeof info,L93(hours),minutes/60,minutes%60,h);
    } else {
        bool empty=ui_swf.p && swfm_getn("MenuHolder.Menu_mc.ItemList.entryList.length")==0;
        snprintf(info,sizeof info,"%s",empty?L93(no_items):L93(shortcut));
    }
    label83(0,41,320,white83,info,true);
    if (!running) {
        label83(0,77,160,white83,wait?L93(minus):L93(up),true);
        label83(160,77,160,white83,wait?L93(plus):L93(down),true);
        label83(0,117,160,white83,wait?L93(minus4):L93(l_hand),true);
        label83(160,117,160,white83,wait?L93(plus4):L93(r_hand),true);
        if (!wait) {
            label83(0,157,160,silver83,L93(slot1),true);
            label83(160,157,160,silver83,L93(slot2),true);
        }
    } else label83(0,110,320,white83,sleeping93?L93(sleeping):L93(waiting),true);
    rule83(190);
    pad_button93(4,154,running?L93(stop):L93(pad_back));
    if (!running) pad_button93(162,154,wait?L93(start):L93(select));
}

static void request_panel93(void) {
    const char *title=L93(menu);
    switch (osk_ui_screen()) {
    case OSK_UI_BARTER: title=L93(barter); break;
    case OSK_UI_TRAIN: title=L93(training); break;
    case OSK_UI_CONTAINER: title=L93(container); break;
    case OSK_UI_BOOK: title=L93(book); break;
    case OSK_UI_LOCK: title=L93(lock); break;
    case OSK_UI_CRAFT: title=L93(craft); break;
    case OSK_UI_WAIT: extra_panel93(true); return;
    case OSK_UI_FAVORITES: extra_panel93(false); return;
    default: break;
    }
    background88(JOURNAL83);
    label83(0,9,320,gold83,title,true);
    rule83(33);
    const char *move=L93(dpad),*act=L93(accept),*extra="";
    switch (osk_ui_screen()) {
    case OSK_UI_LOCK: move=L93(pick); act=L93(turn); break;
    case OSK_UI_BOOK: move=L93(pages); break;
    case OSK_UI_CONTAINER: act=L93(transfer); extra=L93(side); break;
    case OSK_UI_BARTER: act=L93(buy); extra=L93(side); break;
    case OSK_UI_CRAFT: act=L93(make); break;
    case OSK_UI_TRAIN: act=L93(train); break;
    default: break;
    }
    text86(0,62,320,white83,move,true,true);
    text86(0,97,320,white83,act,true,true);
    text86(0,132,320,silver83,extra,true,true);
    rule83(190);
    pad_button93(4,154,L93(pad_back));
    pad_button93(162,154,osk_ui_screen()==OSK_UI_LOCK?L93(cstick):L93(pad_select));
}

static void acquired93(void *user,u32 form,s32 count,u32 ref,int stolen) {
    (void)user;
    osk_app_item_acquired(form,count,ref,stolen);
}
static void stored93(void *user,u32 form,s32 count,u32 ref) {
    (void)user;
    osk_app_item_stored(form,count,ref);
}

static int actor_menu93(int menu,u32 ref,u32 npc,const char *name) {
    if (menu==OSK_QMENU_CARRY)
        return osk_ui_open_container(ref,npc,OSK_CONT_KIND_CORPSE,0,name,0.f);
    OskRecNpc n;
    int found=ui_row("NPC_",npc,&n,sizeof n);
    if (menu==OSK_QMENU_TRAIN) {
        OskRecClas k;
        if (!found || !ui_row("CLAS",n.klass,&k,sizeof k) || k.teaches<0 ||
            k.teaches>=OSK_SKILL_COUNT || !k.max_training) return 0;
        osk_ui_open_train_npc(k.teaches,k.max_training,app_skills_name(k.teaches),ref,npc);
        return 1;
    }
    if (menu!=OSK_QMENU_BARTER) return 0;
    const OskRecLookup *t=ui_tab("VEND");
    const OskCgLook *look=osk_app_player_look();
    for (u32 i=0;t && i<t->hdr.count;i++) {
        OskRecVend v;
        if (!osk_quest_in_faction(osk_quest_app_sys(),ref,t->keys[i]) ||
            !osk_rec_lookup_row_at(t,i,&v,sizeof v) || !v.base) continue;
        OskMerchantInfo mi;
        if (osk_merchant_info(t->keys[i],&mi)) osk_merchant_open(&mi,osk_app_game_days());
        int opposite=(look && look->female)!=(found && (n.acbs_flags&1));
        OskUiBarter b={v.chest,v.base,v.list,v.not_list,v.only_stolen,name,(u8)opposite,0,{0,0},ref};
        return osk_ui_open_barter(&b);
    }
    return 0;
}

/* Consume only one pending request. Never discard the others behind a modal. */
static void requests93(u32 down) {
    if (osk_ui_box_active()) {
        screens84[REQUEST93]=OSK_UI_NONE;
        tab83=REQUEST93;
        osk_app_pause(1);
        return;
    }
    if (osk_ui_active() || osk_dialogue_active()) return;
    static OskAppLootRequest loot;
    u32 ref,base;
    int take,steal,menu;
    static char name[OSK_NAME_LEN];
    if (osk_app_take_loot_request(&loot))
        osk_ui_open_container(loot.ref,loot.base,loot.kind,loot.owned,loot.name,loot.auto_close_s);
    else if ((menu=osk_app_take_actor_menu(&ref,&base,name))) actor_menu93(menu,ref,base,name);
    else if (osk_app_take_lock_request(&ref,&base)) {
        OSK_LOGI("CTR125 lock %08lx level %lu",(unsigned long)ref,(unsigned long)base);
        osk_ui_open_lock(ref,base);
    }
    else if (osk_app_take_book_request(&base,&ref,&take,&steal)) osk_ui_open_book(base,ref,take,steal);
    else if (osk_app_take_use_request(&base)) {
        OskRecFurn f;
        if (!ui_row("UFRN",base,&f,sizeof f)) return;
        if (f.sleep) rest93(1);
        else if (!osk_app_combat_info()->in_combat) osk_ui_open_craft(base);
        else osk_app_message(L93(combat));
    } else if (scene && scene->transition==OSK_APP_TRANSITION_NONE) {
        if (down&KEY_DUP) {
            if (osk_ui_swf_has(OSK_UI_FAVORITES)) osk_ui_open(OSK_UI_FAVORITES);
            else osk_app_message(L93(no_fav));
        } else if (down&KEY_SELECT) rest93(0);
    }
    if (osk_ui_active()) {
        screens84[REQUEST93]=osk_ui_screen();
        tab83=REQUEST93;
        osk_app_pause(1);
        OSK_LOGI("CTR93 requested menu %d",(int)osk_ui_screen());
    }
}

/* SELECT alone waits on release. Consume both edges of a quick-key chord
 * so D-right cannot also trigger the gameplay R2 binding. */
static void requests_input93(u32 *held,u32 *down) {
    static bool pending;
    static u32 consumed;
    const u32 dirs=KEY_DLEFT|KEY_DRIGHT;
    consumed&=*held;
    if (*down&KEY_SELECT) pending=true;
    if (*down&~(KEY_SELECT|dirs)) pending=false;
    u32 quick=(*held&KEY_SELECT)?(*down&dirs):0;
    if (quick) { pending=false; consumed|=quick; }
    *held&=~consumed;
    *down&=~(KEY_SELECT|consumed);
    if (pending && !(*held&KEY_SELECT)) { pending=false; *down|=KEY_SELECT; }
    requests93(*down);
    if (tab83 || osk_ui_active() || osk_dialogue_active()) { pending=false; return; }
    if (quick && scene && scene->transition==OSK_APP_TRANSITION_NONE) {
        OskUiContext ctx={.magic=osk_app_ui_magic()};
        osk_ui_quick_key(&ctx,(quick&KEY_DRIGHT)!=0);
        if (osk_ui_active() || osk_ui_box_active()) {
            screens84[REQUEST93]=osk_ui_screen();
            tab83=REQUEST93;
            osk_app_pause(1);
        }
    }
}
