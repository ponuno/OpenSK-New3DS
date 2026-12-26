/* Host test for the CTR-only expandable cell pool. Run from repository root:
   cc -DOSK_HOST=1 -DOSK_CTR=1 -Iengine -Ishared/include -ffunction-sections \
      -fdata-sections -Wl,--gc-sections -fsanitize=address,undefined -no-pie \
      engine/app/ctr/check_cells96.c engine/asset/asset_shim.c -o build/check_cells96 */
#include "asset/asset_shim.h"
#include <assert.h>
#include <string.h>

int main(void) {
    const size_t mb = 1u << 20;
    void *mem = oskshim_alloc(3 * mb);
    assert(mem);
    OskShimHeap *h = oskshim_heap_create(mem, 3 * mb);
    assert(h);
    void *base = oskshim_heap_alloc(h, 3 * mb - 256);
    assert(base && !oskshim_heap_alloc(h, 4096));
    oskshim_heap_allow_growth(h, 9 * mb);
    unsigned char *p[9];
    for (int i = 0; i < 9; i++) {
        p[i] = oskshim_heap_alloc(h, mb - 128);
        assert(p[i]);
        memset(p[i], i, mb - 128);
    }
    assert(!oskshim_heap_alloc(h, 4096));
    assert(oskshim_heap_growth(h) == 9 * mb);
    for (int i = 0; i < 9; i += 2) oskshim_heap_free(h, p[i]);
    assert(oskshim_heap_growth(h) == 4 * mb);
    for (int i = 1; i < 9; i += 2) {
        assert(p[i][mb - 129] == i);
        oskshim_heap_free(h, p[i]);
    }
    assert(!oskshim_heap_growth(h));
    void *a = oskshim_heap_alloc(h, 4096);
    void *b = oskshim_heap_alloc(h, 4096);
    assert(a && b && oskshim_heap_growth(h) == mb);
    oskshim_heap_free(h, a);
    assert(oskshim_heap_growth(h) == mb);
    oskshim_heap_free(h, b);
    oskshim_heap_free(h, base);
    assert(!oskshim_heap_used(h) && !oskshim_heap_growth(h));
    assert(oskshim_heap_alloc(h, 5 * mb));
    oskshim_heap_release_growth(h);
    assert(!oskshim_heap_used(h));
    oskshim_free(mem);
}
