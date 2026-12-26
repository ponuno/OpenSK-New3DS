#pragma once
#include "lang93.h"
#include "app/app.h"
#include "ui/racemenu.h"
#include "core/log.h"
#include <stdbool.h>
#include <string.h>

/* The platform supplies chargen93_tick(): one neutral, paused game frame.
 * The quest bridge has to observe the open menu before we can close it. */
typedef struct {
    OskCgLook look;
    int new_game;
} Chargen93;

static bool chargen93_begin(Chargen93 *c) {
    if (!osk_app_race_menu_requested() || !osk_cg_race_count()) return false;
    osk_racemenu_first_look(osk_app_player_look(),&c->look);
    if (!osk_cg_look_valid(&c->look) || !osk_app_take_race_menu_request(&c->new_game)) return false;
    if (!c->look.name[0]) strcpy(c->look.name,L93(prisoner));
    return true;
}

static void chargen93_step(Chargen93 *c,int row,int direction) {
    int i=osk_cg_race_find(c->look.race),n=(int)osk_cg_race_count();
    if (i<0 || !n) return;
    /* The core resets incompatible head parts but preserves the name. */
    if (row==0) osk_cg_look_default(&c->look,(i+direction+n)%n,c->look.female);
    if (row==1) osk_cg_look_default(&c->look,i,!c->look.female);
}

/* swkbd returns UTF-8. Its character limit alone cannot bound the byte count
 * of the name in the CHGN save chunk. Reject instead of splitting a glyph. */
static bool chargen93_name(Chargen93 *c,const char *s) {
    while (*s==' ') s++;
    size_t n=strlen(s);
    while (n && s[n-1]==' ') n--;
    if (!n || n>=sizeof c->look.name) return false;
    for (size_t i=0;i<n;i++) if ((unsigned char)s[i]<32) return false;
    memset(c->look.name,0,sizeof c->look.name);
    memcpy(c->look.name,s,n);
    return true;
}

static bool chargen93_apply(const Chargen93 *c) {
    if (!osk_cg_look_valid(&c->look) || !c->look.name[0]) return false;
    bool ok=true;
    for (int i=0;i<30 && !osk_cg_prefetch(&c->look);i++) {
        if (!chargen93_tick()) { ok=false; break; }
    }
    if (ok) osk_app_set_player_look(&c->look);
    osk_cg_prefetch_end();
    const OskCgLook *l=osk_app_player_look();
    return ok && l && l->race==c->look.race && l->female==c->look.female &&
           !strcmp(l->name,c->look.name) && osk_app_player_race()==l->race;
}

/* End-of-replay probe, also runnable against the host engine. No keyboard
 * applet in automation: feed its UTF-8 result to the same validation path. */
static bool chargen93_test(void) {
    if (!osk_app_chargen_available() || osk_cg_race_count()<2 ||
        osk_app_race_menu_requested() || osk_app_race_menu_open()) {
        OSK_LOGE("CTR93 chargen probe needs chargen.osk and idle race menu");
        return false;
    }
    Chargen93 c;
    osk_app_request_race_menu(1);
    if (!chargen93_begin(&c)) return false;
    int paused=osk_app_is_paused();
    osk_app_pause(1);
    bool ok=c.new_game && osk_app_race_menu_open() && chargen93_tick();
    u32 race=c.look.race;
    int sex=c.look.female;
    chargen93_step(&c,0,-1);
    chargen93_step(&c,0,1);
    ok=ok && c.look.race==race && chargen93_name(&c,"  Яра  ") &&
       !chargen93_name(&c,"  ") && !chargen93_name(&c,"123456789012345678901234567890Я");
    chargen93_step(&c,0,1);
    chargen93_step(&c,1,1);
    ok=ok && c.look.race!=race && c.look.female!=sex && !strcmp(c.look.name,"Яра") &&
       chargen93_apply(&c);
    osk_app_race_menu_closed();
    /* Editing an existing player and cancelling must leave the look intact. */
    osk_app_request_race_menu(0);
    if (chargen93_begin(&c)) {
        ok=ok && !c.new_game && chargen93_tick();
        chargen93_step(&c,1,1);
        osk_app_race_menu_closed();
    } else ok=false;
    osk_app_pause(paused);
    const OskCgLook *l=osk_app_player_look();
    ok=ok && !osk_app_race_menu_open() && !osk_app_race_menu_requested() &&
       l && l->female!=sex && l->race==c.look.race && !strcmp(l->name,"Яра") &&
       osk_app_player_look_meshes()->count>0;
    OSK_LOGI("CTR93 chargen %s races %u race %08x female %d meshes %u",ok?"PASS":"FAIL",
             (unsigned)osk_cg_race_count(),l?(unsigned)l->race:0,l?l->female:-1,
             (unsigned)osk_app_player_look_meshes()->count);
    return ok;
}
