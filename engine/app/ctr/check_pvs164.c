/* Exhaustive coverage of mixed visibility, unknown refs and bad membership. */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <osk/world.h>

typedef struct {
    const OskCellBatch *batches;
    const u8 *payload;
    u32 ref_total;
    const OskCellRef *refs;
} CellSlot;
static unsigned mask;
static int pvs_hidden(u32 bit) {
    assert(bit >= 73 && bit < 81);
    return (mask >> (bit - 73)) & 1;
}
#include "../../world/pvs_batch164.h"
typedef struct {
    OskCellBatchTable table;
    OskCellBatch batch;
    u16 list[9];
} Payload;
int main(void) {
    Payload p = {.table = {.ref_offset = offsetof(Payload, list), .ref_count = 9},
                 .batch = {.ref_first = 1}, .list = {99, 3, 5, 6, 2, 0, 4, 7, 1}};
    OskCellRef refs[8] = {0};
    CellSlot s = {&p.batch, (const u8 *)&p, 8, refs};
    for (unsigned i = 0; i < 8; ++i) refs[i].flags = OSK_REFF_BATCHED;
    for (mask = 0; mask < 256; ++mask) {
        unsigned required = 0;
        for (unsigned n = 1; n <= 8; ++n) {
            p.batch.ref_count = n;
            required |= 1u << p.list[n];
            assert(pvs_batch_hidden164(&s, &p.batch, 73) == ((mask & required) == required));
        }
    }
    mask = 255;
    refs[7].flags = 0;
    assert(!pvs_batch_hidden164(&s, &p.batch, 73));
    refs[7].flags = OSK_REFF_BATCHED;
    p.list[8] = 8;
    assert(!pvs_batch_hidden164(&s, &p.batch, 73));
    p.batch.ref_first = ~0u;
    assert(!pvs_batch_hidden164(&s, &p.batch, 73));
    p.batch.ref_first = p.batch.ref_count = 0;
    assert(!pvs_batch_hidden164(&s, &p.batch, 73));
    puts("PASS: 2048 batch visibility combinations, invalid ranges, indices and flags");
}
