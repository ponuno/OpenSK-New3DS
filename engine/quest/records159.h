/* Only for immutable converted tables owned by a single quest system.
 * The table pointer distinguishes identical IDs in NPC_, AREF and PKAI.
 * Store misses too: a levelled list will never become an NPC_ row. */
#ifndef OSK_QUEST_RECORDS159_H
#define OSK_QUEST_RECORDS159_H

typedef struct {
    struct { const void *table, *row; u32 form; } slot[256];
    u32 hits, misses;
} QuestRecords159;

static inline const void *record159(QuestRecords159 *cache, const void *table, u32 form) {
    if (!table) return NULL;
    const u32 i = (form * 2654435761u) >> 24;
    if (cache->slot[i].table == table && cache->slot[i].form == form) {
        cache->hits++;
        return cache->slot[i].row;
    }
    cache->misses++;
    const void *row = osk_rec_find(table, form);
    cache->slot[i].table = table;
    cache->slot[i].form = form;
    cache->slot[i].row = row;
    return row;
}
#endif
