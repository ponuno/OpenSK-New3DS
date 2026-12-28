/* Replay tests for the request-driven menus: real SWF movies, real engine
 * state changes, and clean close. Only used by the automated CTR replay. */
#ifndef OSK_CTR_REQUESTS_TEST93_H
#define OSK_CTR_REQUESTS_TEST93_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/rec_lookup.h"
#include "inventory/inventory.h"
#include "ui/ui_data.h"
#include "ui/ui_swf_craft.h"
#include "ui/ui_swf_int.h"

static void req93_begin(void) {
    screens84[REQUEST93] = osk_ui_screen();
    tab83 = REQUEST93;
    osk_app_pause(1);
}

static bool req93_wait_movie(int max) {
    for (int step = 0; step < max; step++) {
        menu84(0, 0, NULL);
        pace_30();
        if (loaded_frames84 >= 8) return true;
        if (!tab83) return false;
    }
    return loaded_frames84 >= 8;
}

static bool req93_close_start(void) {
    menu84(0, KEY_START, NULL);
    pace_30();
    for (int i = 0; i < 20 && tab83; i++) {
        menu84(0, 0, NULL);
        pace_30();
    }
    return !tab83 && !osk_ui_active();
}

static u32 req93_find_book(void) {
    const OskRecLookup *books = ui_tab("BOOK");
    const OskRecLookup *strs = ui_tab("STRL");
    if (!books || !strs) return 0;
    char *raw = (char *)malloc(8192);
    if (!raw) return 0;
    u32 form = 0;
    for (u32 i = 0; i < books->hdr.count; i++) {
        OskRecBook b;
        if (!ui_row("BOOK", books->keys[i], &b, sizeof b) || !b.text) continue;
        if (osk_rec_lookup_str(strs, b.text, raw, 8192) && strlen(raw) > 800) {
            form = books->keys[i];
            break;
        }
    }
    free(raw);
    return form;
}

static bool requests93_test_book(void) {
    const u32 form = req93_find_book();
    if (!form) {
        OSK_LOGI("CTR93 request book FAIL no readable form");
        return false;
    }
    if (!osk_ui_open_book(form, 0, 0, 0)) {
        OSK_LOGI("CTR93 request book FAIL open %08lx", (unsigned long)form);
        return false;
    }
    req93_begin();
    int phase = 0, wait = 0;
    bool before = false, after = false;
    for (int step = 0; step < 180; step++) {
        u32 down = 0;
        if (phase == 2) { down = KEY_R; phase = 3; wait = 0; }
        else if (phase == 5) { down = KEY_B; phase = 6; wait = 0; }
        menu84(0, down, NULL);
        if (phase == 0 && loaded_frames84 >= 8) {
            if (!land_capture("sdmc:/book93.bgr")) return false;
            show83("sdmc:/book93.raw");
            before = true;
            phase = 1;
        } else if (phase == 1) {
            if (++wait >= 8) phase = 2;
        } else if (phase == 3) {
            if (++wait >= 6) {
                if (!land_capture("sdmc:/bookturn93.bgr")) return false;
                show83("sdmc:/bookturn93.raw");
                after = true;
                phase = 4;
            }
        } else if (phase == 4) {
            phase = 5;
        } else if (phase == 6 && !tab83) {
            break;
        }
        pace_30();
    }
    if (!before || !after || tab83 || osk_ui_active()) {
        OSK_LOGI("CTR93 request book FAIL before %d after %d tab %d", before, after, tab83);
        return false;
    }
    OSK_LOGI("CTR93 request book PASS form %08lx text>800 turn 1", (unsigned long)form);
    return true;
}

static bool requests93_test_lock(bool interactive) {
    const OskRecLookup *locks = ui_tab("ULCK");
    const u32 ref = locks && locks->hdr.count ? locks->keys[0] : 0;
    OskInventory *inv = osk_inv_player();
    if (!inv) return false;
    osk_inv_add(inv, 0x0000000Au, 5, 0);
    const int before = osk_inv_count(inv, 0x0000000Au);
    if (interactive) {
        if (!ctr125_try_lock(ref)) {
            OSK_LOGE("CTR125 missing lock request %08lx picks %d",(unsigned long)ref,before);
            return false;
        }
        requests93(0);
        if (tab83!=REQUEST93 || osk_ui_screen()!=OSK_UI_LOCK) return false;
    } else {
        osk_ui_open_lock(ref, 1);
        req93_begin();
    }
    bool captured = false, opened = false, closed = false;
    int after = before, phase = 0;
    for (int step = 0; step < 230; step++) {
        u32 held = 0, down = 0;
        if (phase == 1) {
            held = KEY_R;
            if (step == 1) down = KEY_R;
        } else if (phase == 2) {
            down = KEY_B;
            phase = 3;
        } else if (phase == 3 && !tab83) {
            closed = true;
            break;
        }
        menu84(held, down, NULL);
        if (!captured && loaded_frames84 >= 50) {
            if (level_probe95) {
                for (int i=0;i<32;i++) { menu84(0,0,NULL); pace_30(); }
                for (int side=0;side<2;side++) {
                    for (int i=0;i<(side?112:57);i++) {
                        menu84(side?KEY_DRIGHT:KEY_DLEFT,0,NULL);
                        pace_30();
                    }
                    OskUiLockPose pose;
                    osk_ui_lock_pose(&pose);
                    OSK_LOGI("CTR95 lock angle %.1f",pose.pick);
                    if ((side?pose.pick:-pose.pick)<89 || !triangles86 ||
                        !land_capture(side?"sdmc:/lock-right.bgr":"sdmc:/lock-left.bgr")) return false;
                }
                for (int i=0;i<54;i++) { menu84(KEY_DLEFT,0,NULL); pace_30(); }
            }
            if (!land_capture("sdmc:/lock93.bgr")) return false;
            show83("sdmc:/lock93.raw");
            captured = true;
            phase = 1;
        } else if (phase == 1) {
            if (!tab83) {
                opened = true;
                closed = true;
                break;
            }
            after = osk_inv_count(inv, 0x0000000Au);
            if (after < before || step > 170) phase = 2;
        }
        pace_30();
    }
    if (!captured || !closed || tab83) {
        OSK_LOGI("CTR93 request lock FAIL captured %d closed %d tab %d", captured, closed, tab83);
        return false;
    }
    if (!opened && after >= before) {
        OSK_LOGI("CTR93 request lock FAIL no state change picks %d -> %d", before, after);
        return false;
    }
    OSK_LOGI("CTR93 request lock PASS picks %d -> %d opened %d broke %d", before, after, opened, after < before);
    return true;
}

static bool requests93_test_craft(void) {
    const OskRecLookup *furns = ui_tab("UFRN");
    u32 furniture = 0;
    for (u32 i = 0; furns && i < furns->hdr.count; i++) {
        OskRecFurn f;
        if (!ui_row("UFRN", furns->keys[i], &f, sizeof f) || f.bench != OSK_BENCH_FORGE) continue;
        if (osk_ui_open_craft(furns->keys[i])) { furniture = furns->keys[i]; break; }
    }
    if (!furniture) {
        OSK_LOGI("CTR93 request craft FAIL no forge");
        return false;
    }
    req93_begin();
    if (!req93_wait_movie(140)) {
        OSK_LOGI("CTR93 request craft FAIL movie");
        return false;
    }
    if (!land_capture("sdmc:/craft93.bgr")) return false;
    show83("sdmc:/craft93.raw");
    OskInventory *inv = osk_inv_player();
    const OskRecLookup *cobj = ui_tab("COBJ");
    int pick = -1;
    u32 product = 0;
    s32 want = 0, have_before = 0;
    for (u32 attempt = 0; attempt < 120 && pick < 0; attempt++) {
        if (attempt >= craft.n) break;
        OskRecCobj c;
        if (!cobj || !osk_rec_lookup_row_at(cobj, craft.row[attempt].rec, &c, sizeof c)) continue;
        u32 parts[16] = {0};
        const u32 np = osk_rec_lookup_list(cobj, c.items, 2, parts, 8);
        if (!np || np > 8) continue;
        bool ok = true;
        for (u32 k = 0; k < np; k++) {
            if (!parts[2 * k] || !parts[2 * k + 1]) continue;
            if (osk_inv_add(inv, parts[2 * k], (s32)parts[2 * k + 1], 0) <= 0) ok = false;
        }
        if (!ok) continue;
        craft_refresh();
        for (u32 j = 0; j < craft.n; j++) {
            if (!craft.row[j].ok) continue;
            pick = (int)j;
            product = craft.row[j].form;
            want = (s32)craft.row[j].count;
            have_before = osk_inv_count(inv, product);
            craft.sel = pick;
            craft.mode->show(&craft.row[pick]);
            craft.mode->choose(&craft.row[pick]);
            break;
        }
    }
    if (pick < 0 || !product || !osk_ui_box_active()) {
        OSK_LOGI("CTR93 request craft FAIL recipe pick %d box %d", pick, osk_ui_box_active());
        return false;
    }
    menu84(KEY_A, KEY_A, NULL);
    pace_30();
    for (int i = 0; i < 10; i++) {
        menu84(0, 0, NULL);
        pace_30();
    }
    const s32 have_after = osk_inv_count(inv, product);
    if (have_after < have_before + want) {
        OSK_LOGI("CTR93 request craft FAIL product %08lx %d -> %d (+%d)",
                 (unsigned long)product, (int)have_before, (int)have_after, (int)want);
        return false;
    }
    if (!land_capture("sdmc:/craftdone93.bgr")) return false;
    show83("sdmc:/craftdone93.raw");
    if (!req93_close_start()) {
        OSK_LOGI("CTR93 request craft FAIL close");
        return false;
    }
    OSK_LOGI("CTR93 request craft PASS furniture %08lx product %08lx %d -> %d",
             (unsigned long)furniture, (unsigned long)product, (int)have_before, (int)have_after);
    return true;
}

static u32 req93_find_container_base(u32 ref) {
    const OskRecLookup *conts = ui_tab("CONT");
    for (u32 i = 0; conts && i < conts->hdr.count && i < 150; i++) {
        const u32 base = conts->keys[i];
        OskInventory *c = osk_loot_open(ref, base, OSK_CONT_KIND_CONTAINER);
        if (c && c->n > 0) return base;
        osk_loot_forget(ref);
    }
    return 0;
}

static bool requests93_test_container(void) {
    const u32 ref = 0x00F93001u;
    const u32 base = req93_find_container_base(ref);
    if (!base) {
        OSK_LOGI("CTR93 request container FAIL no container");
        return false;
    }
    OskInventory *c = osk_loot_open(ref, base, OSK_CONT_KIND_CONTAINER);
    if (level_probe95 && c) {
        osk_inv_add(c,0x00012eb7u,1,0); /* iron sword */
        osk_inv_add(c,0x0001397eu,3,0); /* iron dagger */
    }
    if (!c || !c->n || !osk_ui_open_container(ref, base, OSK_CONT_KIND_CONTAINER, 0, "Test Chest", 0.f)) {
        OSK_LOGI("CTR93 request container FAIL open");
        return false;
    }
    req93_begin();
    if (!req93_wait_movie(140)) {
        OSK_LOGI("CTR93 request container FAIL movie");
        return false;
    }
    for (int i=0;i<20;i++) { menu84(0,0,NULL); pace_30(); }
    if (!land_capture("sdmc:/container93.bgr")) return false;
    show83("sdmc:/container93.raw");
    if (level_probe95) {
        u32 first=osk_ui_swf_item();
        OSK_LOGI("CTR95 loot %08lx triangles %u mapped %u",(unsigned long)first,triangles86,mapped86);
        if (!first || !triangles86 || !mapped86 || !*card.name) return false;
        menu84(KEY_DDOWN,KEY_DDOWN,NULL);
        for (int i=0;i<24;i++) { menu84(0,0,NULL); pace_30(); }
        OSK_LOGI("CTR95 loot %08lx triangles %u mapped %u",(unsigned long)osk_ui_swf_item(),triangles86,mapped86);
        if (!land_capture("sdmc:/loot-next.bgr")) return false;
        show83("sdmc:/loot-next.raw");
        if (!osk_ui_swf_item() || first==osk_ui_swf_item() || !triangles86 || !mapped86 || !*card.name) return false;
        for (int i=0;i<3;i++) if (*card.stats[i] && !*card.values[i]) return false;
    }
    OskInventory *p = osk_inv_player();
    const u32 form = c->s[0].form;
    const s32 before_c = osk_inv_count(c, form), before_p = osk_inv_count(p, form);
    const s32 moved = ui_inv_move(1, 0, 1);
    for (int i = 0; i < 8; i++) { menu84(0, 0, NULL); pace_30(); }
    const bool ok = moved > 0 && osk_inv_count(c, form) < before_c && osk_inv_count(p, form) > before_p;
    if (!req93_close_start()) {
        OSK_LOGI("CTR93 request container FAIL close");
        return false;
    }
    if (!ok) {
        OSK_LOGI("CTR93 request container FAIL transfer %d form %08lx", (int)moved, (unsigned long)form);
        return false;
    }
    OSK_LOGI("CTR93 request container PASS base %08lx moved %d form %08lx", (unsigned long)base, (int)moved, (unsigned long)form);
    return true;
}

static bool requests93_test_barter(void) {
    const u32 ref = 0x00F93002u;
    const u32 base = req93_find_container_base(ref);
    if (!base) {
        OSK_LOGI("CTR93 request barter FAIL no container");
        return false;
    }
    OskInventory *c = osk_loot_open(ref, base, OSK_CONT_KIND_CONTAINER);
    OskInventory *p = osk_inv_player();
    if (!c || !p) return false;
    osk_inv_add(p, OSK_FORM_GOLD, 1000, 0);
    osk_inv_add(c, 0x00012EB7u, 1, 0);
    if (osk_inv_count(c, 0x00012EB7u) <= 0) {
        OSK_LOGI("CTR93 request barter FAIL fixture");
        return false;
    }
    OskUiBarter b;
    memset(&b, 0, sizeof b);
    b.chest = ref;
    b.base = base;
    b.name = "Test Trader";
    if (!osk_ui_open_barter(&b)) {
        OSK_LOGI("CTR93 request barter FAIL open");
        return false;
    }
    req93_begin();
    if (!req93_wait_movie(140)) {
        OSK_LOGI("CTR93 request barter FAIL movie");
        return false;
    }
    if (!land_capture("sdmc:/barter93.bgr")) return false;
    show83("sdmc:/barter93.raw");
    int idx = -1;
    for (u32 i = 0; i < c->n; i++) if (c->s[i].form == 0x00012EB7u) { idx = (int)i; break; }
    if (idx < 0) {
        OSK_LOGI("CTR93 request barter FAIL item");
        return false;
    }
    const s32 gold_before = osk_inv_count(p, OSK_FORM_GOLD);
    const s32 item_before = osk_inv_count(p, 0x00012EB7u);
    const s32 traded = ui_inv_trade(1, (u32)idx, 1, 10);
    for (int i = 0; i < 8; i++) { menu84(0, 0, NULL); pace_30(); }
    const s32 gold_after = osk_inv_count(p, OSK_FORM_GOLD);
    const s32 item_after = osk_inv_count(p, 0x00012EB7u);
    const bool ok = traded == 1 && item_after > item_before && gold_before - gold_after == 10;
    if (!req93_close_start()) {
        OSK_LOGI("CTR93 request barter FAIL close");
        return false;
    }
    if (!ok) {
        OSK_LOGI("CTR93 request barter FAIL trade %d gold %d -> %d item %d -> %d",
                 (int)traded, (int)gold_before, (int)gold_after, (int)item_before, (int)item_after);
        return false;
    }
    OSK_LOGI("CTR93 request barter PASS base %08lx gold %d -> %d item %d -> %d",
             (unsigned long)base, (int)gold_before, (int)gold_after, (int)item_before, (int)item_after);
    return true;
}

static bool requests93_test_settings(void) {
    OskUiSettings *st=osk_ui_settings();
    if (!st || osk_save_io_busy()) return false;
    OskUiSettings old=*st;
    Fe93Settings cfg=fe93.cfg, reload={0};
    st->music_volume=.37f;
    st->difficulty=3;
    ctr93_sync_settings();
    saves93_flush_settings();
    for (int i=0;i<300 && osk_save_io_busy();i++) {
        saves93_handle_io();
        gspWaitForVBlank();
    }
    *st=old;
    fe93.cfg=cfg;
    if (osk_save_io_busy() || saves93.settings_dirty || !fe93_load_settings(&reload) ||
        reload.music!=4 || reload.difficulty!=3) return false;
    u32 cap=0;
    u8 *img=osk_app_saves_image(&cap);
    s64 n=img?osk_save_read_file("sdmc:/3ds/OpenSK/test93-saves/settings.oss",img,cap):-1;
    bool ok=n>0 && osk_ui_settings_from_image(img,(u32)n) &&
            fabsf(st->music_volume-.37f)<.001f && st->difficulty==3;
    *st=old;
    OSK_LOGI("CTR93 settings persist %s bytes %ld",ok?"PASS":"FAIL",(long)n);
    return ok;
}

#endif
