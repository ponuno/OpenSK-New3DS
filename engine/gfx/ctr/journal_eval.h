#pragma once
#include "journal.h"
#include "talk_eval.h"
#include <stdbool.h>
#include <string.h>

// Shared inventory / merchant / rent / journal lookup helpers. Used by the 3DS
// runtime and the host tests so gold and stock arithmetic are verified on PC.
typedef struct {
    uint16_t inv[RW_JOURNAL_MAX_ITEMS];
    int32_t stock[RW_JOURNAL_MAX_STOCK];
    uint8_t equipped[RW_JOURNAL_MAX_ITEMS];
    uint8_t learned[RW_JOURNAL_MAX_ITEMS];
    uint8_t rented;
    uint8_t diseases_cured;
} JrState;

enum { JR_USE_NONE=0, JR_USE_POTION=1, JR_USE_EQUIPPED=2, JR_USE_UNEQUIPPED=3, JR_USE_ALREADY_LEARNED=4, JR_USE_LEARNED=5, JR_USE_UNUSABLE=6 };

static inline const RwJournalQuest *jr_quests(const RwJournalHeader *h) { return (const RwJournalQuest *)((const uint8_t *)h+h->quest_off); }
static inline const RwJournalLog *jr_logs(const RwJournalHeader *h) { return (const RwJournalLog *)((const uint8_t *)h+h->log_off); }
static inline const RwItemDef *jr_items(const RwJournalHeader *h) { return (const RwItemDef *)((const uint8_t *)h+h->item_off); }
static inline const RwStock *jr_stock(const RwJournalHeader *h) { return (const RwStock *)((const uint8_t *)h+h->stock_off); }
static inline const RwMiscText *jr_miscs(const RwJournalHeader *h) { return (const RwMiscText *)((const uint8_t *)h+h->misc_off); }
static inline const char *jr_text(const RwJournalHeader *h) { return (const char *)h+h->text_off; }

static inline const RwJournalQuest *jr_find_quest(const RwJournalHeader *h, uint32_t form) {
    const RwJournalQuest *q=jr_quests(h);
    for (uint32_t i=0;i<h->quest_count && i<RW_JOURNAL_MAX_QUESTS;++i) if (q[i].form_id==form) return &q[i];
    return 0;
}
static inline const RwJournalLog *jr_latest_log(const RwJournalHeader *h, const RwJournalQuest *jq, const DlgQuestState *qs) {
    const RwJournalLog *logs=jr_logs(h), *best=0;
    if (!jq || !qs) return 0;
    for (uint32_t i=0;i<jq->log_count;++i) {
        const RwJournalLog *lg=&logs[jq->log_first+i];
        if (!dlg_eval_stage_done(qs,lg->stage)) continue;
        if (!best || lg->stage>=best->stage) best=lg;
    }
    return best;
}
static inline const RwMiscText *jr_misc(const RwJournalHeader *h, uint32_t id) {
    const RwMiscText *m=jr_miscs(h);
    for (uint32_t i=0;i<h->misc_count;++i) if (m[i].id==id) return &m[i];
    return 0;
}
static inline int jr_item_index(const RwJournalHeader *h, uint32_t form) {
    const RwItemDef *items=jr_items(h);
    for (uint32_t i=0;i<h->item_count && i<RW_JOURNAL_MAX_ITEMS;++i) if (items[i].form_id==form) return (int)i;
    return -1;
}
static inline int jr_stock_row(const RwJournalHeader *h, uint32_t form) {
    const RwStock *st=jr_stock(h);
    for (uint32_t i=0;i<h->stock_count && i<RW_JOURNAL_MAX_STOCK;++i) if (st[i].item_form==form) return (int)i;
    return -1;
}
static inline int jr_sell_price(uint32_t value) {
    int p=(int)(value/3);
    return p<1?1:p;
}
static inline void jr_init_state(const RwJournalHeader *h, JrState *st) {
    memset(st,0,sizeof(*st));
    const RwStock *stock=jr_stock(h);
    for (uint32_t i=0;i<h->stock_count && i<RW_JOURNAL_MAX_STOCK;++i) st->stock[i]=stock[i].stock;
}
// Returns true when bought. Deducts price, decrements finite stock, adds inventory.
static inline bool jr_buy(const RwJournalHeader *h, JrState *st, int *gold, uint32_t form) {
    int row=jr_stock_row(h,form);
    int ii=jr_item_index(h,form);
    if (row<0 || ii<0 || st->stock[row]==0) return false;
    const RwStock *stock=jr_stock(h);
    if (*gold < (int)stock[row].price) return false;
    *gold -= (int)stock[row].price;
    if (st->stock[row]>0) st->stock[row]--;
    if (st->inv[ii]<65535) st->inv[ii]++;
    return true;
}
// Returns true when sold. Pays value/3 (min 1), adds back finite merchant stock.
static inline bool jr_sell(const RwJournalHeader *h, JrState *st, int *gold, uint32_t form) {
    int ii=jr_item_index(h,form);
    if (ii<0 || st->inv[ii]==0) return false;
    const RwItemDef *items=jr_items(h);
    int price=jr_sell_price(items[ii].value);
    st->inv[ii]--;
    *gold += price;
    int row=jr_stock_row(h,form);
    if (row>=0 && st->stock[row]>=0) st->stock[row]++;
    return true;
}
// 1 = paid, 2 = already rented, 3 = not enough gold.
static inline int jr_rent_room(JrState *st, int *gold, int cost) {
    if (st->rented) return 2;
    if (*gold < cost) return 3;
    *gold -= cost;
    st->rented=1;
    return 1;
}
// Uses an inventory item: potion is consumed and cures diseases; spell tome is
// learned once and consumed; apparel toggles equipped (only one apparel at a time).
static inline int jr_use_item(const RwJournalHeader *h, JrState *st, int item_idx) {
    if (item_idx<0 || item_idx>=(int)h->item_count || item_idx>=RW_JOURNAL_MAX_ITEMS) return JR_USE_NONE;
    const RwItemDef *it=&jr_items(h)[item_idx];
    if (st->inv[item_idx]==0) return JR_USE_NONE;
    if (it->flags & RW_ITEM_POTION) {
        st->inv[item_idx]--;
        st->diseases_cured=1;
        return JR_USE_POTION;
    }
    if (it->flags & RW_ITEM_SPELL_TOME) {
        if (st->learned[item_idx]) return JR_USE_ALREADY_LEARNED;
        st->learned[item_idx]=1;
        st->inv[item_idx]--;
        return JR_USE_LEARNED;
    }
    if (it->flags & RW_ITEM_APPAREL) {
        if (st->equipped[item_idx]) { st->equipped[item_idx]=0; return JR_USE_UNEQUIPPED; }
        for (uint32_t i=0;i<h->item_count && i<RW_JOURNAL_MAX_ITEMS;++i) st->equipped[i]=0;
        st->equipped[item_idx]=1;
        return JR_USE_EQUIPPED;
    }
    return JR_USE_UNUSABLE;
}
static inline int jr_learned_count(const RwJournalHeader *h, const JrState *st) {
    int n=0;
    for (uint32_t i=0;i<h->item_count && i<RW_JOURNAL_MAX_ITEMS;++i) if (st->learned[i]) n++;
    return n;
}
