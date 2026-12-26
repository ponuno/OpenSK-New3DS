#ifndef OSK_CTR_REQUESTS_EXTRA_TEST93_H
#define OSK_CTR_REQUESTS_EXTRA_TEST93_H
#include "game/favorites.h"

/* Include after requests_test93.h. Exercise the gameplay shortcuts and
 * movie callbacks, rather than calling the hours/equip handlers ourselves. */
static bool extra93_open(u32 key,OskUiScreen screen,const SwfMenu *movie) {
    u32 held=key,down=key;
    requests_input93(&held,&down);
    if (key==KEY_SELECT && !tab83) {
        held=down=0;
        requests_input93(&held,&down);
    }
    return tab83==REQUEST93 && osk_ui_screen()==screen && req93_wait_movie(150) &&
           ui_swf.p && ui_swf.menu==movie && osk_app_is_paused() && !osk_ui_box_active();
}

static void extra93_press(u32 key,touchPosition touch) {
    if (tab83!=REQUEST93) return;
    u32 held=key,down=key;
    request_pad93(touch,&held,&down);
    menu84(held,down,NULL);
    pace_30();
    for (int i=0;i<3 && tab83==REQUEST93;i++) {
        menu84(0,0,NULL);
        pace_30();
    }
}

static bool extra93_closed(int frames) {
    for (int i=0;i<frames && tab83==REQUEST93;i++) {
        menu84(0,0,NULL);
        pace_30();
    }
    return !tab83 && !osk_ui_active() && !osk_ui_box_active() && !ui_swf.p && !osk_app_is_paused();
}

static bool requests93_test_wait(void) {
    const char *why=osk_app_no_rest(0);
    if (why) {
        OSK_LOGI("CTR93 request wait FAIL precondition: %s",why);
        return false;
    }
    const f32 start=osk_app_game_days();
    const char *phase="open";
    if (!extra93_open(KEY_SELECT,OSK_UI_WAIT,&swf_menu_wait)) goto fail;
    phase="cancel";
    extra93_press(KEY_R,(touchPosition){0});
    extra93_press(KEY_B,(touchPosition){0});
    if (!extra93_closed(30) || osk_app_game_days()!=start) goto fail;
    phase="interrupt";
    if (!extra93_open(KEY_SELECT,OSK_UI_WAIT,&swf_menu_wait)) goto fail;
    extra93_press(KEY_A,(touchPosition){0});
    if (osk_ui_wait_fade()<=0.f) goto fail;
    extra93_press(KEY_B,(touchPosition){0});
    if (!extra93_closed(30) || osk_app_game_days()!=start || osk_ui_wait_fade()!=0.f) goto fail;
    phase="slider";
    if (!extra93_open(KEY_SELECT,OSK_UI_WAIT,&swf_menu_wait)) goto fail;
    extra93_press(KEY_R,(touchPosition){0});
    if (!ui_swf.p || swfm_getn("SleepWaitMenu_mc.HoursSlider.value")!=5) goto fail;
    extra93_press(KEY_L,(touchPosition){0});
    extra93_press(KEY_TOUCH,(touchPosition){.px=240,.py=85});
    if (!ui_swf.p || swfm_getn("SleepWaitMenu_mc.HoursSlider.value")!=2) goto fail;
    phase="hours";
    extra93_press(KEY_A,(touchPosition){0});
    if (!extra93_closed(120) || fabsf((osk_app_game_days()-start)*24.f-2.f)>.01f ||
        osk_ui_wait_fade()!=0.f) goto fail;
    OSK_LOGI("CTR93 request wait PASS cancel interrupt hours 2");
    return true;
fail:
    OSK_LOGI("CTR93 request wait FAIL %s tab %d hours %.3f",phase,tab83,(osk_app_game_days()-start)*24.f);
    return false;
}

static bool requests93_test_favorites(void) {
    const u32 forms[]={0x12eb7,0x1397e}; /* iron sword and dagger */
    OskInventory *inv=osk_inv_player();
    if (!inv) return false;
    u32 saved[OSK_FAVORITES_MAX],keys[]={osk_favorite_key(0),osk_favorite_key(1)};
    u32 bytes=osk_favorites_save(saved,sizeof saved);
    bool added[2]={false,false},ok=false;
    OskInvEquipStats old,now;
    osk_inv_equip_stats(&old);
    const char *phase="fixture";
    for (int i=0;i<2;i++) if (!osk_inv_count(inv,forms[i])) {
        if (osk_inv_add(inv,forms[i],1,0)!=1) goto done;
        added[i]=true;
    }
    osk_inv_empty_hands();
    osk_favorites_load(forms,sizeof forms);
    phase="cancel";
    if (!extra93_open(KEY_DUP,OSK_UI_FAVORITES,&swf_menu_favs)) goto done;
    extra93_press(KEY_B,(touchPosition){0});
    if (!extra93_closed(45) || osk_inv_is_equipped(forms[0]) || osk_inv_is_equipped(forms[1])) goto done;
    phase="select";
    if (!extra93_open(KEY_DUP,OSK_UI_FAVORITES,&swf_menu_favs)) goto done;
    /* Localized sorting can put the dagger first. The movie exposes the
       source index, not the visible row, to its equip callback. */
    const double first=swfm_getn("MenuHolder.Menu_mc.selectedIndex");
    if (first==1) extra93_press(KEY_DDOWN,(touchPosition){0});
    extra93_press(KEY_A,(touchPosition){0});
    osk_inv_equip_stats(&now);
    OSK_LOGI("CTR93 favorites first %.0f selected %.0f weapon %08lx",first,
             swfm_getn("MenuHolder.Menu_mc.selectedIndex"),(unsigned long)now.weapon);
    if (now.weapon!=forms[0]) goto done;
    phase="navigate and bind";
    extra93_press(first==1?KEY_DUP:KEY_DDOWN,(touchPosition){0});
    extra93_press(KEY_DRIGHT,(touchPosition){0});
    if (osk_favorite_key(1)!=forms[1]) goto done;
    phase="left hand";
    extra93_press(KEY_TOUCH,(touchPosition){.px=75,.py=120});
    osk_inv_equip_stats(&now);
    if (now.offhand_weapon!=forms[1] || now.weapon!=forms[0]) goto done;
    phase="close";
    extra93_press(KEY_B,(touchPosition){0});
    if (!extra93_closed(45)) goto done;
    phase="quick key";
    u32 held=KEY_SELECT|KEY_DRIGHT,down=held;
    requests_input93(&held,&down);
    if ((held|down)&KEY_DRIGHT) goto done;
    held=down=0;
    requests_input93(&held,&down);
    osk_inv_equip_stats(&now);
    ok=!tab83 && !osk_ui_active() && now.weapon==forms[1];
done:
    osk_favorites_load(saved,bytes);
    for (int i=0;i<2;i++) {
        if (keys[i]) osk_favorite_key_set(i,keys[i]);
        if (added[i]) osk_inv_remove(inv,forms[i],1);
    }
    osk_inv_empty_hands();
    if (old.weapon || old.scroll) osk_inv_equip_hand(old.weapon?old.weapon:old.scroll,0,1);
    u32 left=old.offhand_weapon?old.offhand_weapon:old.offhand_scroll?old.offhand_scroll:old.torch?old.torch:old.shield;
    if (left) osk_inv_equip_hand(left,1,1);
    OSK_LOGI("CTR93 request favorites %s %s",ok?"PASS":"FAIL",phase);
    return ok;
}
#endif
