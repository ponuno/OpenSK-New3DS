// Heap layout for both 3DSX/64MB and CIA New3DS extended memory (178MB).
// libctru's default split asks for a ~146MB application heap in 178MB mode,
// which exceeds the 128MB heap VA window on 3DS and Azahar. Reserve 76 MiB
// for 1.1.1's quest tables, stance clips and menu VM; give the rest to the
// linear heap used by textures and GPU-resident buffers.
#include <3ds.h>
#include <3ds/allocator/mappable.h>
#include <3ds/env.h>
#include <3ds/os.h>
#include <3ds/result.h>
#include <3ds/svc.h>

#define MB (1024u * 1024u)

extern char *fake_heap_start;
extern char *fake_heap_end;
u32 __ctru_heap, __ctru_linear_heap;
u32 __ctru_heap_size, __ctru_linear_heap_size;
// libctru moves the main stack to fake_heap_start + __stacksize__ and keeps
// the heap after it. The original 32 KB default overflows in the SWF engine's
// key-event call chain; reserve 1 MB instead.
u32 __stacksize__ = 0x100000;

void __system_allocateHeaps(void) {
    Handle reslimit = 0;
    s64 maxCommit = 0, currentCommit = 0;
    ResourceLimitType type = RESLIMIT_COMMIT;
    if (R_FAILED(svcGetResourceLimit(&reslimit, CUR_PROCESS_HANDLE)) ||
        R_FAILED(svcGetResourceLimitLimitValues(&maxCommit, reslimit, &type, 1)) ||
        R_FAILED(svcGetResourceLimitCurrentValues(&currentCommit, reslimit, &type, 1))) {
        svcBreak(USERBREAK_PANIC);
        return;
    }
    svcCloseHandle(reslimit);
    u32 remaining = (u32)(maxCommit - currentCommit) & ~0xFFFu;
    if (remaining >= 150 * MB) {
        __ctru_heap_size = 76 * MB;
        __ctru_linear_heap_size = (remaining - __ctru_heap_size) & ~0xFFFu;
        if (__ctru_linear_heap_size > 120 * MB) {
            __ctru_linear_heap_size = 120 * MB;
            __ctru_heap_size = (remaining - __ctru_linear_heap_size) & ~0xFFFu;
        }
    } else {
        __ctru_linear_heap_size = (remaining / 2) & ~0xFFFu;
        __ctru_heap_size = remaining - __ctru_linear_heap_size;
        if (__ctru_heap_size > 24 * MB) {
            __ctru_heap_size = 24 * MB;
            __ctru_linear_heap_size = remaining - __ctru_heap_size;
            if (__ctru_linear_heap_size > 32 * MB) {
                __ctru_linear_heap_size = 32 * MB;
                __ctru_heap_size = remaining - __ctru_linear_heap_size;
            }
        }
    }
    if (__ctru_heap_size + __ctru_linear_heap_size > remaining)
        svcBreak(USERBREAK_PANIC);
    if (R_FAILED(svcControlMemory(&__ctru_heap, OS_HEAP_AREA_BEGIN, 0, __ctru_heap_size,
                                  MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE)))
        svcBreak(USERBREAK_PANIC);
    if (R_FAILED(svcControlMemory(&__ctru_linear_heap, 0, 0, __ctru_linear_heap_size,
                                  MEMOP_ALLOC_LINEAR, MEMPERM_READ | MEMPERM_WRITE)))
        svcBreak(USERBREAK_PANIC);
    mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
    fake_heap_start = (char *)__ctru_heap;
    fake_heap_end = fake_heap_start + __ctru_heap_size;
}
