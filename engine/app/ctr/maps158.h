/* One outstanding read on Core 1. The game thread owns slot metadata;
   the reader only writes the selected byte buffer until publishing done.
   No mesh pointers, GPU objects or texture cache locks cross threads. */
#include <stdatomic.h>
enum { SLOTS158=16, BYTES158=128*128*2, HINTS158=128 };
static struct {
    Thread thread;
    LightEvent wake;
    atomic_bool stop,paused,done;
    u8 *data;
    unsigned id[SLOTS158],age[SLOTS158],bytes[SLOTS158];
    unsigned slot,offset,size,clock;
    bool active,ok,discard;
    u16 hints[HINTS158];
    unsigned head,tail;
    unsigned submitted,completed,hits,late,failed,evicted,sync,peak;
    u64 background,foreground;
} io158;

static void reader158(void *unused) {
    (void)unused;
    OSK_LOGI("CTR160 textures observed %ld",(long)svcGetProcessorID());
    for (;;) {
        LightEvent_Wait(&io158.wake);
        if (atomic_load(&io158.stop)) return;
        if (atomic_load(&io158.paused)) {
            io158.ok=false;
        } else {
            u64 start=svcGetSystemTick();
            io158.ok=osk_file_read_at(&map_file,io158.offset,
                io158.data+io158.slot*BYTES158,io158.size)==io158.size;
            io158.background+=svcGetSystemTick()-start;
        }
        atomic_store(&io158.done,true);
    }
}

static void start158(void) {
    if (!residency121 || map_file.fd<0) return;
    io158.data=memalign(128,SLOTS158*BYTES158);
    if (!io158.data) return;
    LightEvent_Init(&io158.wake,RESET_ONESHOT);
    io158.thread=threadCreate(reader158,NULL,32768,0x36,ctr_reader160,false);
    if (!io158.thread) { free(io158.data); io158.data=NULL; }
    OSK_LOGI("CTR158 reader %u slots %u",io158.thread!=NULL,SLOTS158);
}

static void finish158(void) {
    if (!io158.active || !atomic_load(&io158.done)) return;
    io158.active=false;
    if (io158.ok) io158.completed++;
    else io158.failed++;
    if (io158.discard || !io158.ok) io158.id[io158.slot]=0;
}

static void stop158(void) {
    if (!io158.thread) return;
    atomic_store(&io158.stop,true);
    LightEvent_Signal(&io158.wake);
    threadJoin(io158.thread,UINT64_MAX);
    threadFree(io158.thread);
    io158.thread=NULL;
    finish158();
    free(io158.data);
    io158.data=NULL;
    OSK_LOGI("CTR158 submitted %u completed %u hits %u late %u failed %u evicted %u sync %u peak_us %u background_ms %.2f foreground_ms %.2f",
        io158.submitted,io158.completed,io158.hits,io158.late,io158.failed,io158.evicted,
        io158.sync,io158.peak,io158.background*(1000./SYSCLOCK_ARM11),io158.foreground*(1000./SYSCLOCK_ARM11));
}

/* Mesh creation runs on the game thread. Resolve at most eight material
   keys per mesh and retain just the IDs of missing diffuse maps. */
static void hint158(const OskMeshHeader *h) {
    if (!io158.thread || !h || h->magic!=OSK_MESH_MAGIC) return;
    const OskMaterial *mat=(const void *)((const u8 *)h+h->material_offset);
    for (unsigned j=0;j<h->material_count && j<8;j++) {
        unsigned id=ctr_sky_map(mat[j].diffuse_key);
        if (!id || maps[id].tex.data) continue;
        if (io158.tail-io158.head==HINTS158) io158.head++;
        io158.hints[io158.tail++%HINTS158]=id;
    }
}

/* Also consider submeshes in the published draw list that did not fit
   the current view. Bound the scan and stop on the first cold material. */
static void ahead158(const OskAppFrame *f) {
    static unsigned cursor;
    if (!io158.thread || io158.head!=io158.tail || atomic_load(&io158.paused)) return;
    unsigned n=f->draws.count;
    for (unsigned j=0;j<48 && j<n;j++) {
        if (cursor>=n) cursor=0;
        const OskDrawItem *d=f->draws.items+cursor++;
        if (!d->mesh || d->lod || d->particles || d->bones ||
            (d->pass!=OSK_PASS_OPAQUE && d->pass!=OSK_PASS_ALPHA_TEST)) continue;
        const u8 *base=(const void *)(uintptr_t)d->mesh;
        const OskMeshHeader *h=(const void *)base;
        if (h->magic!=OSK_MESH_MAGIC || d->submesh>=h->submesh_count) continue;
        const OskSubmesh *s=(const OskSubmesh *)(base+h->submesh_offset)+d->submesh;
        if (s->material>=h->material_count) continue;
        const OskMaterial *mat=(const OskMaterial *)(base+h->material_offset)+s->material;
        unsigned id=ctr_sky_map(mat->diffuse_key);
        if (!id || maps[id].tex.data) continue;
        for (unsigned i=0;i<SLOTS158;i++) if (io158.id[i]==id) { id=0; break; }
        if (id) {
            io158.hints[io158.tail++%HINTS158]=id;
            return;
        }
    }
}

/* Called after submission, never on a loader or audio callback. */
static void schedule158(void) {
    if (!io158.thread || atomic_load(&io158.paused)) return;
    finish158();
    if (io158.active) return;
    for (unsigned k=0;k<16 && io158.head!=io158.tail;k++) {
        unsigned id=io158.hints[io158.head++%HINTS158];
        const typeof(*maps) *m=maps+id;
        if (m->tex.data) continue;
        unsigned slot=0;
        bool found=false;
        for (unsigned i=0;i<SLOTS158;i++) {
            if (io158.id[i]==id) { found=true; break; }
            if (!io158.id[i] || (io158.id[slot] && io158.age[i]<io158.age[slot])) slot=i;
        }
        if (found) continue;
        unsigned pixels=m->w*m->h;
        unsigned bytes=!m->packed?pixels*2:!m->rgb?pixels:
            C3D_TexCalcTotalSize(pixels/2,C3D_TexCalcMaxLevel(m->w,m->h));
        if (!bytes || bytes>BYTES158 || (u64)m->stream+bytes>map_file.size) continue;
        if (io158.id[slot]) io158.evicted++;
        io158.id[slot]=id;
        io158.age[slot]=++io158.clock;
        io158.slot=slot;
        io158.offset=m->stream;
        io158.size=io158.bytes[slot]=bytes;
        io158.active=true;
        io158.discard=false;
        io158.submitted++;
        atomic_store(&io158.done,false);
        LightEvent_Signal(&io158.wake);
        return;
    }
}

static bool read158(unsigned id,void *dst,unsigned bytes) {
    if (io158.thread) {
        finish158();
        for (unsigned i=0;i<SLOTS158;i++) {
            if (io158.id[i]!=id) continue;
            if (io158.active && io158.slot==i) {
                io158.late++;
                io158.discard=true;
                break;
            }
            io158.id[i]=0;
            if (io158.bytes[i]!=bytes) break;
            memcpy(dst,io158.data+i*BYTES158,bytes);
            io158.hits++;
            return true;
        }
    }
    u64 start=svcGetSystemTick();
    bool ok=osk_file_read_at(&map_file,maps[id].stream,dst,bytes)==bytes;
    u64 elapsed=svcGetSystemTick()-start;
    io158.sync++;
    io158.foreground+=elapsed;
    unsigned us=elapsed*1000000ULL/SYSCLOCK_ARM11;
    if (us>io158.peak) io158.peak=us;
    return ok;
}
