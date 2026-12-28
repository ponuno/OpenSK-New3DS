#pragma once
#include <stdatomic.h>
#include "gpu173.h"

/* Core 2 remains the sole owner of draw order, stamps, and palette budgets.
 * Only publish immutable position jobs. A slow or absent helper never stalls
 * the producer: it drains any unclaimed spans itself at the end of the pass. */
enum { CHUNK172=256, SPANS172=256, BONES172=768 };
typedef struct {
    float (*dst)[3],(*rows)[12];
    const u8 *src;
    const OskMeshHeader *mesh;
    const Skin95Ref *refs;
    unsigned count,pal;
} Span172;
typedef struct { unsigned vertices,rigid,palettes,bones,packed; } Stats172;
static struct {
    atomic_uint ready,next;
    struct { bool gpu; union { Span172 span; Job173 job; }; } spans[SPANS172];
    float rows[BONES172][12];
    unsigned bones,starts,frames,overflow;
    Stats172 core2,core3;
    bool active,started;
} work172;

static void begin172(bool active) {
    work172.active=active;
    if (!active) return;
    atomic_store(&work172.ready,0);
    atomic_store(&work172.next,0);
    work172.bones=0;
}
static bool queue172(float dst[][3],const u8 *src,unsigned n,const OskMeshHeader *h,
                     float rows[][12],unsigned pal,const Skin95Ref *refs) {
    if (!work172.active || n<128) return false;
    unsigned tail=atomic_load_explicit(&work172.ready,memory_order_relaxed);
    if (pal>BONES172-work172.bones || n>(SPANS172-tail)*CHUNK172) {
        work172.overflow++;
        return false;
    }
    float (*copy)[12]=work172.rows+work172.bones;
    memcpy(copy,rows,pal*sizeof *copy);
    work172.bones+=pal;
    for (unsigned j=0;j<n;j+=CHUNK172) {
        work172.spans[tail].gpu=false;
        work172.spans[tail++].span=(Span172){dst+j,copy,refs?src:src+j*h->vertex_stride,
            h,refs?refs+j:NULL,n-j<CHUNK172?n-j:CHUNK172,pal};
    }
    atomic_store_explicit(&work172.ready,tail,memory_order_release);
    return true;
}
static void queue173(const Job173 *job) {
    unsigned tail=atomic_load_explicit(&work172.ready,memory_order_relaxed);
    if (tail>=SPANS172) {
        work172.overflow++;
        prepare173(job);
        return;
    }
    work172.spans[tail].gpu=true;
    work172.spans[tail].job=*job;
    atomic_store_explicit(&work172.ready,tail+1,memory_order_release);
}
static void consume172(void *arg) {
    Stats172 *stats=arg;
    unsigned i=atomic_load_explicit(&work172.next,memory_order_relaxed);
    while (i<atomic_load_explicit(&work172.ready,memory_order_acquire)) {
        if (!atomic_compare_exchange_weak_explicit(&work172.next,&i,i+1,
                memory_order_relaxed,memory_order_relaxed)) continue;
        if (work172.spans[i].gpu) {
            const Job173 *job=&work172.spans[i].job;
            prepare173(job);
            stats->palettes++;
            stats->bones+=job->pal;
            stats->packed+=job->count;
        } else {
            const Span172 *s=&work172.spans[i].span;
            stats->rigid+=skin_positions93(s->dst,s->src,s->count,s->mesh,s->rows,s->pal,s->refs);
            stats->vertices+=s->count;
        }
        i=atomic_load_explicit(&work172.next,memory_order_relaxed);
    }
}
static void assist172(void) {
    if (!work172.active || work172.started ||
        atomic_load(&work172.ready)<=atomic_load(&work172.next)) return;
    work172.started=true;
    work172.starts++;
    ctr_geometry149_start(consume172,&work172.core3);
}
static void join172(void) {
    if (!work172.active) return;
    if (work172.started) ctr_geometry149_join();
    work172.started=false;
    work172.active=false;
    if (atomic_load(&work172.ready)) work172.frames++;
    skin_rigid+=work172.core2.rigid+work172.core3.rigid;
    work172.core2.rigid=work172.core3.rigid=0;
}
