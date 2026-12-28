#pragma once
/* Kept in the quest instance, never serialized. Mode 2 checks every shortcut
 * against the original traversal and uses the original answer on mismatch. */
extern int lookup176;
extern unsigned aliasHits176,aliasMiss176,refSkips176,abilityHits176,checks176,errors176;
static inline void mark176(OskQuestSys *qs,u32 i) {
    if (i<8192) qs->occupied176[i>>5]|=1u<<(i&31);
}
static inline u32 next176(const OskQuestSys *qs,u32 first) {
    if (!lookup176 || qs->ref_cap>8192 || first>=qs->ref_cap) return first;
    u32 j=first>>5, bits=qs->occupied176[j] & (~0u<<(first&31));
    while (!bits && ++j<(qs->ref_cap+31)/32) bits=qs->occupied176[j];
    u32 i=bits?j*32+(u32)__builtin_ctz(bits):qs->ref_cap;
    if (lookup176==2) {
        u32 k=first;
        while (k<qs->ref_cap && !qs->refs[k].form) k++;
        checks176++;
        if (k!=i) { errors176++; return k; }
    }
    refSkips176+=i-first;
    return i;
}
/* Preserve first-match order even with duplicate effects in a loaded save.
 * Store only indices: the value (actor) is writable through osk_q_kv. */
static inline int effects176(const OskQuestSys *qs) {
    OskQuestSys *q=(OskQuestSys *)qs;
    if (!q->abilityValid176) {
        q->abilityCount176=0;
        for (u32 i=0;i<q->kv_cap;i++) {
            if (q->kv[i].kind!=KV_ABILITY) continue;
            if (q->abilityCount176==64) { q->abilityValid176=-1; return 0; }
            q->ability176[q->abilityCount176++]=i;
        }
        q->abilityValid176=1;
    }
    return q->abilityValid176>0;
}
