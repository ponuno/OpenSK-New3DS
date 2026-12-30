/* Only the fresh Riverwood skills replay calls this. No save is written. */
static bool probe188(void) {
    OskInventory *inv=osk_inv_player();
    osk_inv_add(inv,0x1397e,3,0);
    osk_inv_add(inv,0x12eb7,1,0);
    home83(NULL); show83("sdmc:/skills95-home188.raw");
    for (int tab=MAGIC83;tab<=ITEMS83;tab++) {
        tab83=tab;
        osk_app_pause(1);
        bool moving=false;
        for (int t=0;t<120 && tab83==tab;t++) {
            u32 key=osk_ui_box_active()?KEY_A:0;
            menu84(key,key,NULL);
            pace_30();
            if (!moving && abs(slide188.offset)>65 && abs(slide188.offset)<245)
                moving=skills95_probe_shot(tab==MAGIC83?"magic-slide":"items-slide");
            if (!key && browse188.ready && loaded_frames84>=26 && !osk_ui_box_active()) break;
        }
        OSK_LOGI("CTR188 tab %d ready %d rows %d",tab,browse188.ready,browse188.count);
        if (tab83!=tab || !browse188.ready || !browse188.count) return false;
        menu84(KEY_B,KEY_B,NULL);
        if (!browse188.grid || !skills95_probe_shot(tab==MAGIC83?"spells-grid":"items-grid")) return false;
        u32 down=KEY_TOUCH;
        touch188((touchPosition){.px=tab==ITEMS83?267:158,.py=54},&down);
        menu84(KEY_TOUCH,down,NULL);
        if (browse188.grid || !browse188.count) return false;
        for (int t=0;t<24;t++) {
            down=t?0:KEY_TOUCH;
            if (!t) touch188((touchPosition){.px=126,.py=browse188.count>1?83:54},&down);
            menu84(down,down,NULL); pace_30();
        }
        OSK_LOGI("CTR188 selected %d %d %s model %08lx triangles %u",tab,browse188.row,
                 card.name,(unsigned long)ui_swf.item,triangles86);
        if (!skills95_probe_shot(tab==MAGIC83?"magic188":"items188")) return false;
        if (strstr(browse188.detail.description,"<font")) return false;
        if (tab==ITEMS83) {
            int before=osk_inv_count(inv,browse188.selected.form);
            menu84(KEY_Y,KEY_Y,NULL);
            if (!osk_ui_quantity_active()) return false;
            menu84(KEY_B,KEY_B,NULL);
            if (osk_ui_quantity_active() || osk_inv_count(inv,browse188.selected.form)!=before) return false;
            menu84(KEY_DUP,KEY_DUP,NULL);
        }
        menu84(KEY_L,KEY_L,NULL);
        for (int t=0;t<8;t++) { menu84(0,0,NULL); pace_30(); }
        OSK_LOGI("CTR188 equip %d %s state %u",tab,card.name,(unsigned)browse188.selected.equip);
        if (browse188.selected.equip!=2 && browse188.selected.equip!=4) return false;
        if (!skills95_probe_shot(tab==MAGIC83?"magic-left":"items-left")) return false;
        int fav=browse188.selected.favorite;
        menu84(KEY_X,KEY_X,NULL);
        for (int t=0;t<8 && osk_ui_box_active();t++) menu84(KEY_A,KEY_A,NULL);
        menu84(0,0,NULL);
        if (browse188.selected.favorite==fav) return false;
        menu84(KEY_X,KEY_X,NULL);
        if (browse188.selected.favorite!=fav) return false;
        /* Look at an empty category with both keyboard and touch input. */
        menu84(KEY_B,KEY_B,NULL);
        for (int k=0;k<categories188();k++) if (!browse188.counts[k]) {
            down=KEY_TOUCH;
            touch188((touchPosition){.px=53+(k%3)*106,.py=54+40*(k/3)},&down);
            menu84(KEY_TOUCH,down,NULL);
            if (browse188.count || ui_swf.item) return false;
            menu84(KEY_A,KEY_A,NULL);
            if (tab83!=tab || osk_ui_quantity_active()) return false;
            menu84(KEY_B,KEY_B,NULL);
            break;
        }
        OSK_LOGI("CTR188 favorites and empty category PASS tab %d",tab);
        menu84(KEY_B,KEY_B,NULL);
        for (int t=0;t<20 && tab83;t++) { pace_30(); menu84(0,0,NULL); }
        if (tab83 || osk_ui_active()) return false;
    }
    return true;
}
