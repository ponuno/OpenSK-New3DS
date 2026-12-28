#pragma once
static bool city171(unsigned world) {
    return world==0x1a26f || world==0x1691d || world==0x16bb4 ||
           world==0x16d71 || world==0x37edf;
}
/* The existing per-part packets certify each contiguous span. Keep their
 * addresses in sync when a changed suffix relocates a matching prefix.
 * The list only holds this batch's hits in the inactive, append-only bank. */
enum { WORDS171=8, MASKS171=64 };
typedef struct {
    u64 bits[WORDS171-1];
    unsigned slot;
} Extended171;
static struct {
    Packet *prefix[MODEL_PARTS];
    unsigned count,whole,merged,indices,relocated,large;
    Extended171 extra[2][MASKS171];
} runs171;

/* Most parts fit the inline 64 bits. Collisions in the extension table
 * invalidate reuse, never visibility. The owner is the full slot number. */
static void save171(unsigned b,unsigned slot,const u64 *bits,unsigned words) {
    Extended171 *e=&runs171.extra[b][slot%MASKS171];
    e->slot=slot;
    memcpy(e->bits,bits+1,(words-1)*sizeof(u64));
}

static void relocate171(unsigned old,unsigned next) {
    for (unsigned j=0;j<runs171.count;j++) {
        Packet *p=runs171.prefix[j];
        p->start=next+(p->start-old);
    }
    runs171.relocated+=runs171.count;
    runs171.count=0;
}

static bool match171(const Packet *p,unsigned b,unsigned slot,unsigned first,
                     unsigned len,unsigned delta,const u64 *bits,unsigned words) {
    if (!packet_matches96(p,b,first,len,delta,bits[0])) return false;
    if (words<=1) return true;
    const Extended171 *e=&runs171.extra[b][slot%MASKS171];
    return e->slot==slot && !memcmp(e->bits,bits+1,(words-1)*sizeof(u64));
}

static void finish171(void) {
    if (!runs171.count) return;
    runs171.whole++;
    runs171.merged+=runs171.count>1;
    Packet *first=runs171.prefix[0],*last=runs171.prefix[runs171.count-1];
    runs171.indices+=last->start+last->count-first->start;
    runs171.count=0;
}
