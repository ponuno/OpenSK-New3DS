int ctr_forge(void) {
    const OskRecLookup *t=ui_tab("COBJ");
    OskInventory *p=osk_inv_player();
    const u32 dagger=0x1397e,iron=0x5ace4,strips=0x800e4;
    for (u32 i=0;t && i<t->hdr.count;i++) {
        OskRecCobj c;
        if (!osk_rec_lookup_row_at(t,i,&c,sizeof c) || c.created!=dagger || c.count!=1 ||
            !allowed(&c,0,dagger) || parts_of(i,(Part[MAX_PARTS]){0})!=2) continue;
        int n=osk_inv_count(p,dagger),a=osk_inv_count(p,iron),b=osk_inv_count(p,strips);
        CraftRow row={.form=dagger,.rec=i,.count=c.count};
        craft.f.keyword=c.bench;
        craft.f.skill=OSK_AV_SMITHING;
        craft.row=&row;
        craft.n=1;
        craft.sel=0;
        osk_inv_add(p,iron,1,0);
        osk_inv_add(p,strips,1,0);
        make(NULL,0);
        craft.row=NULL;
        craft.n=0;
        return osk_inv_count(p,dagger)==n+1 && osk_inv_count(p,iron)==a && osk_inv_count(p,strips)==b;
    }
    return 0;
}
