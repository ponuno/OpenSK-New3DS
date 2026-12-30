#include "app/ctr/catalog188.h"
int ctr_items188(void) { return (int)V.n; }
int ctr_item188(int i,Row188 *out,Detail188 *d) {
    const OskInvStack *s=stack_of(i);
    if (!s || V.cont) return 0;
    OskItemInfo it={0};
    osk_inv_stack_info(s,&it);
    unsigned flag=item_flag(it.kind);
    unsigned cat=flag?1+__builtin_ctz(flag):10;
    int equip=0;
    if (s->flags&OSK_INVF_EQUIPPED) {
        equip=1;
        if (it.kind==OSK_ITEM_WEAPON && it.anim_type>=1 && it.anim_type<=4)
            equip=(s->flags&OSK_INVF_EQUIP_L)?((s->flags&OSK_INVF_EQUIP_R)?4:2):3;
    }
    *out=(Row188){.form=s->form,.category=cat,.kind=it.kind,.count=s->count,.equip=equip,
                  .favorite=osk_favorite(s->form),.stolen=!!(s->flags&OSK_INVF_STOLEN)};
    snprintf(out->name,sizeof out->name,"%s",it.name);
    if (d) {
        SwfVal o=ui_swf_item_card(&it,s->count,s->flags);
        d->model=s->form;
        d->weight=it.weight;
        d->value=it.value;
        const int armor=it.kind==OSK_ITEM_ARMOR;
        if (armor || it.kind==OSK_ITEM_WEAPON || it.kind==OSK_ITEM_AMMO) {
            d->stat=(int)swf_tonum(W.p,swf_get(W.p,o,armor?"armor":"damage"));
            double change=swf_tonum(W.p,swf_get(W.p,o,armor?"armorChange":"damageChange"));
            if (isfinite(change)) d->delta=(int)change;
        }
        if (it.kind==OSK_ITEM_INGREDIENT) {
            for (int k=0;k<4 && k<(int)it.effect_count;k++) {
                char key[]="itemEffect0"; key[10]+=(char)k;
                const char *name=swf_tostr(W.p,swf_get(W.p,o,key));
                size_t used=strlen(d->description);
                snprintf(d->description+used,sizeof d->description-used,"%s%s",k?", ":"",name&&*name?name:"?");
            }
        } else snprintf(d->description,sizeof d->description,"%s",swf_tostr(W.p,swf_get(W.p,o,"effects")));
    }
    return 1;
}
void ctr_use188(int i,u32 action) {
    const OskInvStack *s=stack_of(i);
    if (!s || V.cont) return;
    if (action==OSK_BTN_SQUARE) {
        Q_.kind=1; Q_.idx=V.row[i].idx;
        osk_ui_open_quantity(NULL,1,s->count,1,swf_qty_cb,NULL);
    } else if (action==OSK_BTN_TRIANGLE) {
        if (s->kind==OSK_ITEM_KEY || s->kind==OSK_ITEM_MISC || s->kind==OSK_ITEM_GOLD)
            osk_ui_notice("You cannot favorite that item.");
        else osk_favorite_toggle(s->form);
        osk_ui_help_first(OSK_HELP_FAVORITES);
    } else ui_inv_activate_stack_hand(V.row[i].idx,action==OSK_BTN_L);
}
int ctr_gems188(int i) {
    const OskInvStack *s=stack_of(i);
    return s && s->kind==OSK_ITEM_WEAPON && gem_list(s->form)?(int)G_.n:0;
}
u32 ctr_gem188(int i,int use) {
    if ((u32)i>=G_.n) return 0;
    u32 form=G_.gem[i];
    if (use) gem_used(i);
    return form;
}
void ctr_totals188(char *weight,unsigned cap,char *gold,unsigned size) {
    const OskInventory *inv=osk_inv_player();
    int h=ui_has_perk_cb(NULL,OSK_PERK_CONDITIONING)||s_ui_bless_weightless_armor;
    int l=ui_has_perk_cb(NULL,OSK_PERK_UNHINDERED)||s_ui_bless_weightless_armor;
    OskInvEnchBonuses eb;
    osk_inv_total_bonuses(&eb);
    int max=300+5*(W.ctx->skills?(int)W.ctx->skills->attribute_ups[2]:0)+
            (ui_has_perk_cb(NULL,OSK_PERK_EXTRA_POCKETS)?100:0)+(int)floorf(eb.av_mod[32]+s_ui_bless_carry_bonus+.5f);
    snprintf(weight,cap,"%.1f / %d",osk_inv_carry_weight(inv,h,l),max);
    snprintf(gold,size,"%ld",(long)osk_inv_count(inv,OSK_FORM_GOLD));
}
