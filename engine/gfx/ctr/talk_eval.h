#pragma once
#include "talk.h"
#include <math.h>
#include <stdbool.h>
#include <string.h>

// Condition evaluator for dialogue.bin v2, shared by the 3DS runtime and the
// host test. Skyrim CTDA functions are evaluated where the state is known:
// quest stages, faction membership, speaker identity/voice/sex/cell, player
// race/sex/cell/gold, globals and talked-to-PC. Conditions the prototype has
// no state for (aliases, Papyrus variables, inventory, locations, ...) are
// treated as true so they never hide lines that the game data allows.
enum { DLG_MAX_QUESTS = 32, DLG_MAX_DONE = 32, DLG_MAX_NPCS = 16 };

typedef struct {
    uint32_t form;
    int stage;
    bool running;
    uint16_t done_count;
    uint16_t done[DLG_MAX_DONE];
} DlgQuestState;

typedef struct {
    const RwDlgHeader *h;
    const RwDlgNpc *npcs;
    const RwDlgTopic *topics;
    const RwDlgText *greets, *resps;
    const RwDlgCond *conds;
    const RwDlgFaction *factions;
    const RwDlgQuest *quests;
    const RwDlgGlobal *globals;
    const char *text;
    DlgQuestState qstate[DLG_MAX_QUESTS];
    uint32_t player_race, player_cell;
    int player_sex; // 0 male, 1 female
    int gold;
    uint8_t talked[DLG_MAX_NPCS];
} DlgEval;

static inline int dlg_eval_cmp(float a, float b, uint8_t op) {
    switch (op) {
    case 0: return fabsf(a-b)<0.001f;
    case 1: return fabsf(a-b)>=0.001f;
    case 2: return a>b+0.0005f;
    case 3: return a>=b-0.0005f;
    case 4: return a<b-0.0005f;
    case 5: return a<=b+0.0005f;
    default: return 1;
    }
}
static inline void dlg_eval_init(DlgEval *e, const RwDlgHeader *h) {
    memset(e, 0, sizeof(*e));
    e->h=h;
    e->npcs=(const RwDlgNpc *)((const uint8_t *)h+h->npc_off);
    e->topics=(const RwDlgTopic *)((const uint8_t *)h+h->topic_off);
    e->greets=(const RwDlgText *)((const uint8_t *)h+h->greet_off);
    e->resps=(const RwDlgText *)((const uint8_t *)h+h->response_off);
    e->conds=(const RwDlgCond *)((const uint8_t *)h+h->cond_off);
    e->factions=(const RwDlgFaction *)((const uint8_t *)h+h->faction_off);
    e->quests=(const RwDlgQuest *)((const uint8_t *)h+h->quest_off);
    e->globals=(const RwDlgGlobal *)((const uint8_t *)h+h->global_off);
    e->text=(const char *)h+h->text_off;
    uint32_t qn=h->quest_count<DLG_MAX_QUESTS?h->quest_count:DLG_MAX_QUESTS;
    for (uint32_t i=0;i<qn;++i) e->qstate[i].form=e->quests[i].form_id;
}
static inline int dlg_eval_quest_index(const DlgEval *e, uint32_t form) {
    uint32_t qn=e->h->quest_count<DLG_MAX_QUESTS?e->h->quest_count:DLG_MAX_QUESTS;
    for (uint32_t i=0;i<qn;++i) if (e->qstate[i].form==form) return (int)i;
    return -1;
}
static inline const char *dlg_eval_quest_edid(const DlgEval *e, uint32_t form, uint16_t *len) {
    for (uint32_t i=0;i<e->h->quest_count && i<DLG_MAX_QUESTS;++i)
        if (e->quests[i].form_id==form) {
            if (len) *len=e->quests[i].edid_len;
            return e->quests[i].edid_len?e->text+e->quests[i].edid_off:"";
        }
    if (len) *len=0;
    return "";
}
static inline uint32_t dlg_eval_quest_form_by_edid(const DlgEval *e, const char *edid) {
    size_t n=strlen(edid);
    for (uint32_t i=0;i<e->h->quest_count && i<DLG_MAX_QUESTS;++i)
        if (e->quests[i].edid_len==n && !memcmp(e->text+e->quests[i].edid_off,edid,n)) return e->quests[i].form_id;
    return 0;
}
static inline bool dlg_eval_stage_done(const DlgQuestState *q, uint32_t stage) {
    for (uint32_t i=0;i<q->done_count;++i) if (q->done[i]==stage) return true;
    return false;
}
static inline bool dlg_eval_set_stage(DlgEval *e, uint32_t form, int stage, int running) {
    int qi=dlg_eval_quest_index(e, form);
    if (qi<0) return false;
    DlgQuestState *q=&e->qstate[qi];
    bool changed=q->stage!=stage || (running>=0 && q->running!=(running!=0));
    q->stage=stage;
    if (running>=0) q->running=running!=0;
    if (stage>0 && !dlg_eval_stage_done(q,(uint32_t)stage)) {
        if (q->done_count<DLG_MAX_DONE) { q->done[q->done_count++]=(uint16_t)stage; changed=true; }
    }
    return changed;
}
static inline float dlg_eval_global(const DlgEval *e, uint32_t form) {
    for (uint32_t i=0;i<e->h->global_count;++i) if (e->globals[i].form_id==form) return e->globals[i].value;
    return 0.f;
}
static inline bool dlg_eval_has_faction(const DlgEval *e, const RwDlgNpc *sp, uint32_t faction) {
    for (uint32_t i=0;i<sp->faction_count;++i) {
        const RwDlgFaction *f=&e->factions[sp->faction_first+i];
        if (f->form_id==faction) return true;
    }
    return false;
}
static inline int dlg_eval_faction_rank(const DlgEval *e, const RwDlgNpc *sp, uint32_t faction) {
    for (uint32_t i=0;i<sp->faction_count;++i) {
        const RwDlgFaction *f=&e->factions[sp->faction_first+i];
        if (f->form_id==faction) return f->rank==0xFF?-1:(int)f->rank;
    }
    return -1;
}
static inline bool dlg_eval_cond_one(const DlgEval *e, const RwDlgCond *c, const RwDlgNpc *sp, int si) {
    if (c->flags&2) return true; // value is a GLOB id: unsupported
    uint8_t run=c->run_on;
    switch (c->func) {
    case 56: { // GetQuestRunning
        int qi=dlg_eval_quest_index(e,c->param1);
        return dlg_eval_cmp(qi>=0 && e->qstate[qi].running?1.f:0.f,c->value,c->op);
    }
    case 58: { // GetStage
        int qi=dlg_eval_quest_index(e,c->param1);
        return dlg_eval_cmp(qi>=0?(float)e->qstate[qi].stage:0.f,c->value,c->op);
    }
    case 59: { // GetStageDone(quest, stage)
        int qi=dlg_eval_quest_index(e,c->param1);
        bool done=qi>=0 && dlg_eval_stage_done(&e->qstate[qi],c->param2);
        return dlg_eval_cmp(done?1.f:0.f,c->value,c->op);
    }
    case 74: // GetGlobalValue
        return dlg_eval_cmp(dlg_eval_global(e,c->param1),c->value,c->op);
    case 72: { // GetIsID
        if (run==0) return dlg_eval_cmp(sp && sp->form_id==c->param1?1.f:0.f,c->value,c->op);
        if (run==1) return dlg_eval_cmp(0.f,c->value,c->op);
        return true;
    }
    case 426: { // GetIsVoiceType
        if (run==0) return dlg_eval_cmp(sp && sp->voice_type==c->param1?1.f:0.f,c->value,c->op);
        return true;
    }
    case 71: { // GetInFaction
        if (run==0) return dlg_eval_cmp(sp && dlg_eval_has_faction(e,sp,c->param1)?1.f:0.f,c->value,c->op);
        if (run==1) return dlg_eval_cmp(0.f,c->value,c->op);
        return true;
    }
    case 73: { // GetFactionRank
        if (run==0) return dlg_eval_cmp(sp?(float)dlg_eval_faction_rank(e,sp,c->param1):-1.f,c->value,c->op);
        return true;
    }
    case 70: { // GetIsSex
        if (run==0) return dlg_eval_cmp(sp?(float)sp->sex:(float)e->player_sex,c->value,c->op);
        if (run==1) return dlg_eval_cmp((float)e->player_sex,c->value,c->op);
        return true;
    }
    case 131: // GetPCIsSex
        return dlg_eval_cmp(e->player_sex==(int)c->param1?1.f:0.f,c->value,c->op);
    case 130: // GetPCIsRace
        return dlg_eval_cmp(e->player_race==c->param1?1.f:0.f,c->value,c->op);
    case 67: { // GetInCell
        if (run==0) return dlg_eval_cmp(sp && sp->cell==c->param1?1.f:0.f,c->value,c->op);
        if (run==1) return dlg_eval_cmp(e->player_cell==c->param1?1.f:0.f,c->value,c->op);
        return true;
    }
    case 46: // GetDead (all dialogue NPCs are alive)
        if (run==0 || run==1) return dlg_eval_cmp(0.f,c->value,c->op);
        return true;
    case 47: // GetItemCount (no inventory yet: count 0 for speaker/player)
        if (run==0 || run==1) return dlg_eval_cmp(0.f,c->value,c->op);
        return true;
    case 48: // GetGold
        return dlg_eval_cmp((float)e->gold,c->value,c->op);
    case 50: // GetTalkedToPC
        if (run==0) return dlg_eval_cmp(si>=0 && si<DLG_MAX_NPCS && e->talked[si]?1.f:0.f,c->value,c->op);
        return true;
    default:
        return true; // alias/script/location/inventory conditions: unsupported here
    }
}
static inline bool dlg_eval_topic(const DlgEval *e, const RwDlgNpc *sp, int si, const RwDlgTopic *tp) {
    const RwDlgCond *c=e->conds+tp->cond_first;
    bool all=true, group=false, in_group=false;
    for (uint32_t i=0;i<tp->cond_count;++i) {
        bool r=dlg_eval_cond_one(e,&c[i],sp,si);
        group=in_group?(group||r):r;
        in_group=true;
        if (!(c[i].flags&1)) { // no OR-with-next: close group
            if (!group) { all=false; break; }
            in_group=false; group=false;
        }
    }
    if (in_group && !group) all=false;
    return all;
}
