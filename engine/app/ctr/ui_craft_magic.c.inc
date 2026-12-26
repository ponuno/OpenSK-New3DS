int ctr_brew(void) {
    OskInventory *p=osk_inv_player();
    const u32 wheat=0x4b0ba,flower=0x77e1c;
    int a=osk_inv_count(p,wheat),b=osk_inv_count(p,flower);
    if (!osk_inv_add(p,wheat,1,0) || !osk_inv_add(p,flower,1,0)) return 0;
    craft.f.skill=OSK_AV_ALCHEMY;
    alchemy_open();
    A.pick[0]=wheat; A.pick[1]=flower; A.n=2;
    alchemy_craft();
    if (osk_inv_count(p,wheat)!=a || osk_inv_count(p,flower)!=b) return 0;
    for (u32 i=0;i<p->n;i++) {
        u32 f=p->s[i].form;
        OskItemInfo it;
        if (osk_item_made(f) && osk_items_get(f,&it) && it.kind==OSK_ITEM_POTION && it.effect_count)
            return osk_ingr_known(wheat) && osk_ingr_known(flower);
    }
    return 0;
}
int ctr_enchant(void) {
    OskInventory *p=osk_inv_player();
    const u32 gem=0x2e4ff,dagger=0x1397e;
    craft.f.skill=OSK_AV_ENCHANTING;
    enchant_open();
    s_take=0x896ae;
    u32 effect=base_of(ui_item_ench(s_take));
    if (!effect || !osk_inv_add(p,s_take,1,0)) return 0;
    take(NULL,0);
    if (!osk_ench_known(effect) || !fits(effect,dagger)) return 0;
    int stones=osk_inv_count(p,gem);
    if (!osk_inv_count(p,dagger)) osk_inv_add(p,dagger,1,0);
    if (!osk_inv_add(p,gem,1,0)) return 0;
    E.pick[ITEM]=dagger; E.pick[ENCH]=effect; E.pick[SOUL]=gem;
    enchant(NULL,0);
    for (u32 i=0;i<p->n;i++) {
        const OskMadeItem *m=osk_item_made(p->s[i].form);
        if (m && m->base==dagger && m->ench==effect && m->max_charge>0)
            return osk_inv_count(p,gem)==stones;
    }
    return 0;
}
