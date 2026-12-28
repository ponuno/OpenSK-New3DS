/* Only full-detail CTR batches. Cell parsing has already validated the table
 * and its index array. Missing remaps and invalid membership fail open. */
static int pvs_batch_hidden164(const CellSlot *s, const OskCellBatch *cb, u32 first_bit) {
    const OskCellBatchTable *table = (const OskCellBatchTable *)s->batches - 1;
    if (!cb->ref_count || (u64)cb->ref_first + cb->ref_count > table->ref_count) return 0;
    const u16 *list = (const u16 *)(s->payload + table->ref_offset) + cb->ref_first;
    for (u32 j = 0; j < cb->ref_count; j++) {
        u32 index = list[j];
        if (index >= s->ref_total || !(s->refs[index].flags & OSK_REFF_BATCHED) ||
            !pvs_hidden(first_bit + index)) return 0;
    }
    return 1;
}
