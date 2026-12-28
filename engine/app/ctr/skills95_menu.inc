/* Appended to the CTR build copy of ui_swf_skills.c. */
#include "app/ctr/skills95_core.h"
int skills95_ring_valid(void) {
    SwfVal list=swf_get(W.p,swf_path(W.p,"_global.StatsMenu"),"SkillStatsA");
    double length=swf_tonum(W.p,swf_get(W.p,list,"length"));
    if (length!=5*SKILLS) {
        OSK_LOGW("CTR95 ring length %.0f",length);
        return 0;
    }
    for (int i=0;i<SKILLS;i++) {
        char key[12],name[64];
        snprintf(key,sizeof key,"%d",5*i+1);
        swfm_skill_name(k_ring[i],name,sizeof name);
        const char *actual=swf_tostr(W.p,swf_get(W.p,list,key));
        const char *expected=swf_tostr(W.p,swfm_str(name));
        if (!name[0] || actual[0]=='#' || strcmp(expected,actual)) {
            OSK_LOGW("CTR95 ring %d expected '%s' got '%s'",i,expected,actual);
            return 0;
        }
    }
    return 1;
}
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
