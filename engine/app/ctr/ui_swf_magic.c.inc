// A sign's STAT may not be installed. Keep the fallback tied to the selected
// spell's school and kind rather than a translated name or a hash of the STAT.
#include "app/ctr/catalog188.h"
static int school188;
int ctr_magic_school(void) { return school188; }
int ctr_spells188(void) { return (int)V.n; }
int ctr_spell188(int i,Row188 *out,Detail188 *d) {
    if ((u32)i>=V.n) return 0;
    const Row *r=V.row+i;
    const OskUiSpell *s=&r->s;
    int cat=s->kind==OSK_UI_SHOUT?7:s->kind==OSK_UI_POWER?8:s->kind==OSK_UI_ACTIVE?9:1;
    for (int j=0;cat==1 && j<5;j++) if (k_school[j].av==r->av) cat=j+2;
    *out=(Row188){.form=s->form,.category=cat,.kind=s->kind,.count=1,.equip=s->equip,
                  .favorite=s->kind!=OSK_UI_ACTIVE && osk_favorite(s->form)};
    snprintf(out->name,sizeof out->name,"%s",r->name);
    if (d) {
        SwfVal o=info(r);
        d->model=sign_of(r);
        d->school=school188=s->kind==OSK_UI_SPELL?r->av:0;
        d->words=s->words;
        d->remaining=s->left;
        snprintf(d->description,sizeof d->description,"%s",swf_tostr(W.p,swf_get(W.p,o,"effects")));
        if (s->kind!=OSK_UI_ACTIVE)
            snprintf(d->cost,sizeof d->cost,"%s",swf_tostr(W.p,swf_get(W.p,o,"spellCost")));
        if (s->kind==OSK_UI_SPELL)
            snprintf(d->level,sizeof d->level,"%s",swf_tostr(W.p,swf_get(W.p,o,"castLevel")));
        if (s->kind==OSK_UI_ACTIVE) ui_spell_name(s,d->level,sizeof d->level);
    }
    return 1;
}
void ctr_cast188(int i,u32 action) {
    if ((u32)i>=V.n || V.row[i].s.kind==OSK_UI_ACTIVE) return;
    const Row *r=V.row+i;
    if (action==OSK_BTN_SQUARE) { unlock_selected_shout(r); return; }
    if (action==OSK_BTN_TRIANGLE) {
        osk_favorite_toggle(r->s.form);
        osk_ui_help_first(OSK_HELP_FAVORITES);
    } else if (W.ctx->magic && (r->s.kind!=OSK_UI_SHOUT || r->s.words)) {
        W.ctx->magic->select(r->s.form,action==OSK_BTN_L);
    }
    fill();
}
