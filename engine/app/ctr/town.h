#include "game/rec_lookup.h"
#include "ui/ui_swf_int.h"
#include "ui/ui_data.h"

enum { LUCAN=0x13487, CLAW_QUEST=0x39645, SHOP=0x133c9 };
static const OskAppFrame *scene;
static unsigned steps;
static bool step_input(OskInput input) {
    hidScanInput();
    if (!aptMainLoop() || (hidKeysDown()&KEY_START)) return false;
    osk_prof_frame_begin();
    scene=osk_app_frame(&input,1.f/30);
    osk_prof_frame_end();
    ++steps;
    if (!scene || !land_draw(scene)) return false;
    pace_30();
    return scene!=NULL;
}
static bool step(unsigned pressed,unsigned held) {
    return step_input((OskInput){.pressed=pressed,.buttons=held|pressed});
}
static bool idle(unsigned n) {
    while (n--) if (!step(0,0)) return false;
    return true;
}
static bool settle(unsigned count) {
    for (unsigned i=0;i<600;i++) {
        if (!step(0,0)) return false;
        if (scene->transitions_done>=count && scene->transition==OSK_APP_TRANSITION_NONE &&
            !osk_app_ground_pending()) return true;
    }
    return false;
}
static bool door(u32 ref,u32 destination) {
    if (!idle(15)) return false;
    OSK_LOGI("CTR91 door %08lx at %.1f %.1f %.1f",(unsigned long)scene->door_target,
             scene->player_pos[0],scene->player_pos[1],scene->player_pos[2]);
    unsigned next=scene->transitions_done+1;
    if (scene->door_target!=ref || !step(OSK_BTN_CROSS,0) || !settle(next)) return false;
    float z=scene->player_pos[2];
    if (!idle(30)) return false;
    OSK_LOGI("CTR91 entered %08lx z %.1f -> %.1f static %lu",(unsigned long)scene->location_form,
             z,scene->player_pos[2],(unsigned long)scene->static_instances);
    return scene->location_form==destination && scene->player_pos[2]>=z-64;
}
static bool barter(void) {
    const OskRecLookup *t=ui_tab("VEND");
    OSK_LOGI("CTR91 vendors %lu",t?(unsigned long)t->hdr.count:0ul);
    OskMerchantInfo m;
    for (u32 i=0;t && i<t->hdr.count;i++) {
        if (!osk_quest_in_faction(osk_quest_app_sys(),LUCAN,t->keys[i]) || !osk_merchant_info(t->keys[i],&m)) continue;
        if (!m.base || !m.chest) continue;
        OskInventory *shop=osk_merchant_open(&m,osk_app_game_days()),*p=osk_inv_player();
        OSK_LOGI("CTR91 chest %08lx stock %u",(unsigned long)m.chest,shop?(unsigned)shop->n:0);
        OskUiBarter b={.chest=m.chest,.base=m.base,.name="Lucan"};
        if (!shop || !osk_ui_open_barter(&b)) return false;
        float buy,sell;
        osk_merchant_prices(osk_app_player_get_av(17),osk_app_player_perks(),LUCAN,&buy,&sell);
        osk_inv_add(p,OSK_FORM_GOLD,1000,0);
        int gold=osk_inv_count(p,OSK_FORM_GOLD),other=osk_merchant_gold(m.chest);
        bool ok=false;
        for (u32 j=0;j<shop->n;j++) {
            u32 form=shop->s[j].form;
            OskItemInfo it={0};
            osk_items_get(form,&it);
            if (form==OSK_FORM_GOLD || it.value<2 || it.value*buy>gold) continue;
            int price=lroundf(it.value*buy),had=osk_inv_count(p,form),stock=osk_inv_count(shop,form);
            if (ui_inv_trade(1,j,1,gold+1) || osk_inv_count(p,form)!=had || osk_inv_count(p,OSK_FORM_GOLD)!=gold) break;
            ok=price>0 && ui_inv_trade(1,j,1,price)==1 && osk_inv_count(p,form)==had+1 &&
               osk_inv_count(shop,form)==stock-1 && osk_inv_count(p,OSK_FORM_GOLD)==gold-price &&
               osk_merchant_gold(m.chest)==other+price;
            OSK_LOGI("CTR91 trade %08lx price %d gold %d -> %d vendor %d -> %d ok %d",(unsigned long)form,
                     price,gold,(int)osk_inv_count(p,OSK_FORM_GOLD),other,(int)osk_merchant_gold(m.chest),ok);
            break;
        }
        osk_ui_open(OSK_UI_NONE);
        return ok;
    }
    return false;
}
static bool quest(void) {
    OskQuestSys *q=osk_quest_app_sys();
    if (!q) return false;
    for (int i=0;i<30 && osk_quest_get_stage(q,CLAW_QUEST)<5;i++) if (!idle(30)) return false;
    int start=osk_quest_get_stage(q,CLAW_QUEST);
    OSK_LOGI("CTR91 MS13 stage %d",start);
    if (!osk_dialogue_begin(LUCAN)) return false;
    const u32 topics[]={0x39621,0x5d46f};
    unsigned chosen=0;
    for (int i=0;i<30 && osk_dialogue_active();i++) {
        const OskDialogueView *v=osk_dialogue_view();
        if (v->speaking) osk_dialogue_skip();
        else if (v->nchoices && chosen<2) {
            unsigned j=0;
            while (j<v->nchoices && v->choice_topic[j]!=topics[chosen]) ++j;
            if (j==v->nchoices || !osk_dialogue_choose(j)) break;
            OSK_LOGI("CTR91 choice %08lx",(unsigned long)topics[chosen]);
            ++chosen;
        }
        if (!idle(4)) return false;
        if (osk_quest_get_stage(q,CLAW_QUEST)>=10) break;
    }
    osk_dialogue_end();
    if (!idle(30)) return false;
    int end=osk_quest_get_stage(q,CLAW_QUEST);
    OSK_LOGI("CTR91 MS13 %d -> %d",start,end);
    return chosen==2 && start>=5 && start<10 && end==10;
}
static bool fight(void) {
    const u32 ref=0x13482;
    OskActorState a;
    if (!osk_actors_get_loaded(ref,&a) || a.dead) return false;
    const OskAppCombatInfo before=*osk_app_combat_info();
    if (!before.weapon_drawn && (!step(OSK_BTN_SQUARE,0) || !idle(36))) return false;
    bool reaction=false;
    float low=before.av[0];
    for (int i=0;i<900;i++) {
        if (!osk_actors_get_loaded(ref,&a)) return false;
        if (a.dead) break;
        reaction|=a.combat>=3;
        if (i%10==0) osk_app_teleport((float[]){a.pos[0],a.pos[1]-80,a.pos[2]},0);
        if (i==8) land_capture("sdmc:/alvor56.bgr");
        if (!step(i%30==0?OSK_BTN_R:0,0)) return false;
        const OskAppCombatInfo *c=osk_app_combat_info();
        low=fminf(low,c->av[0]);
        if (i%60==29 || c->dead) OSK_LOGI("CTR91 duel %d hits %lu damage %.1f received %lu hp %.1f AI %u",
            i,(unsigned long)c->npc_hits,c->last_blow,(unsigned long)c->hits_taken,low,(unsigned)a.combat);
        if (c->dead) break;
    }
    const OskAppCombatInfo c=*osk_app_combat_info();
    OSK_LOGI("CTR91 fight %08lx AI %d dead %u kills %lu hits %lu taken %lu hp %.1f -> %.1f",
             (unsigned long)ref,reaction,(unsigned)a.dead,(unsigned long)c.kills,(unsigned long)c.npc_hits,
             (unsigned long)c.hits_taken,before.av[0],low);
    if (!a.dead || c.kills<=before.kills || c.npc_hits<=before.npc_hits) return false;
    OskInventory *body=osk_loot_open(ref,a.npc_id,OSK_CONT_KIND_CORPSE),*p=osk_inv_player();
    if (!body || !body->n) return false;
    u32 item=body->s[0].form;
    int had=osk_inv_count(p,item),stock=osk_inv_count(body,item);
    if (osk_inv_transfer(body,0,1,p,0)!=1) return false;
    osk_loot_touch(ref);
    body=osk_loot_open(ref,a.npc_id,OSK_CONT_KIND_CORPSE);
    OSK_LOGI("CTR91 loot %08lx count %d -> %d",(unsigned long)item,had,(int)osk_inv_count(p,item));
    return body && osk_inv_count(body,item)==stock-1 && osk_inv_count(p,item)==had+1 &&
           reaction && c.hits_taken>before.hits_taken && low<before.av[0] && !c.dead;
}
static bool town(void) {
    if (!settle(0) || !idle(60)) return false;
    osk_app_teleport((float[]){21965,-45656,-118},2.35619f);
    if (!door(0x1341f,SHOP)) return false;
    if (!idle(45) || !screen.last_parts || !land_capture("sdmc:/shop56.bgr")) return false;
    OSK_LOGI("CTR91 shop parts %u free %lu KiB",screen.last_parts,(unsigned long)linearSpaceFree()/1024);
    bool progress=quest(),trade=barter();
    OSK_LOGI("CTR91 quest %d trade %d",progress,trade);
    osk_app_teleport((float[]){-191,-437,0},3.14159f);
    if (!door(0x133e9,0x3c) || !idle(60)) return false;
    bool combat=fight();
    return progress && trade && combat;
}
