/* Appended to the CTR build copy of ui_swf_skills.c. */
#include "app/ctr/skills95_core.h"
extern int skills95_first(OskUiBoxFn fn);
int skills95_question(void) { return skills95_first(take); }
int skills95_refresh_pending(void) {
    return V.tree && V.perks && W.ctx && W.ctx->skills && V.rev!=W.ctx->skills->rev;
}

Skills95 skills95_view(void) {
    Skills95 v={.skill=k_ring[V.at]};
    const Node *n=selected();
    if (!n) return v;
    v.owned=n->owned;
    v.ranks=n->ranks;
    v.form=n->perk[n->next<n->ranks?n->next:n->ranks-1];
    OskRecPerk p;
    if (ui_row("PERK",v.form,&p,sizeof p)) ui_stru(p.name,v.name,sizeof v.name);
    if (n->next<n->ranks) {
        u32 prev=0;
        v.open=perk_open(v.form,&v.need,&prev);
        if (prev && ui_row("PERK",prev,&p,sizeof p)) ui_stru(p.name,v.required,sizeof v.required);
    }
    return v;
}
