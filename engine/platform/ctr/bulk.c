// Only the upstream object is redirected here, never libctru or newlib.
// Keep small and frequently resized objects on the normal heap; put large
// game data in an independent TLSF pool backed by linear memory.
#include <3ds.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include "core/heap.h"
#include "core/log.h"

/* The world starts with 3 MiB instead of 12. Return four of the nine
 * released MiB to linear allocations for streamed meshes and textures. */
enum { CAPACITY=36u<<20, THRESHOLD=64u<<10 };
static void *pool;
static OskHeap *heap;
static LightLock lock;
static unsigned failures;

bool ctr_bulk_init(void) {
    LightLock_Init(&lock);
    pool=linearAlloc(CAPACITY);
    if (pool) heap=osk_heap_create(pool,CAPACITY);
    return heap!=NULL;
}
unsigned ctr_bulk_stats(OskHeapStats *stats) {
    LightLock_Lock(&lock);
    osk_heap_stats(heap,stats);
    unsigned n=failures;
    LightLock_Unlock(&lock);
    return n;
}
static bool bulk(const void *p) {
    return pool && (uintptr_t)p-(uintptr_t)pool<CAPACITY;
}
static void *allocate(size_t n,size_t align) {
    void *p=NULL;
    if (heap && n>=THRESHOLD && n<CAPACITY && align<CAPACITY) {
        LightLock_Lock(&lock);
        p=osk_heap_alloc(heap,n,align);
        LightLock_Unlock(&lock);
    }
    if (!p) p=align?memalign(align,n):malloc(n);
    if (!p && n) {
        if (failures < 8) {
            OskHeapStats st;
            memset(&st, 0, sizeof st);
            if (heap) {
                LightLock_Lock(&lock);
                osk_heap_stats(heap, &st);
                LightLock_Unlock(&lock);
            }
            OSK_LOGE("CTR bulk alloc failed %u bytes align %u (pool used %u free %u largest %u)",
                     (unsigned)n, (unsigned)align, (unsigned)st.used, (unsigned)st.free,
                     (unsigned)st.largest_free);
        }
        if (heap) {
            LightLock_Lock(&lock);
            ++failures;
            LightLock_Unlock(&lock);
        }
    }
    return p;
}
void *ctr_malloc(size_t n) { return allocate(n,0); }
void *ctr_aligned_alloc(size_t align,size_t n) { return allocate(n,align); }
void *ctr_calloc(size_t count,size_t size) {
    if (size && count>SIZE_MAX/size) return NULL;
    size_t n=count*size;
    void *p=allocate(n,0);
    if (p && n) memset(p,0,n);
    return p;
}
void ctr_free(void *p) {
    if (!bulk(p)) { free(p); return; }
    LightLock_Lock(&lock);
    osk_heap_free(heap,p);
    LightLock_Unlock(&lock);
}
void *ctr_realloc(void *p,size_t n) {
    if (!p) return ctr_malloc(n);
    if (!n) { ctr_free(p); return NULL; }
    if (!bulk(p)) return realloc(p,n);
    size_t old=osk_heap_block_size(p);
    if (old>=n) return p;
    void *q=ctr_malloc(n);
    if (q) { memcpy(q,p,old); ctr_free(p); }
    return q;
}
