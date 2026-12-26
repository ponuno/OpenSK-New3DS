# CTR memory analysis for Test45 (read-only; no implementation edits)

## Current layout
`engine/gfx/ctr/heaps.c` `__system_allocateHeaps`: in N3DS extended mode (commit >= 150 MB) the newlib heap is fixed at 64 MB and the linear heap gets the rest (~106 MB). Evidence: `build/ctr-shared/azahar44.log:4.181` "heap 65536 KiB ... linear free 48765 KiB" (measured after `ctr_bulk_init`); real-hardware `hardware43.log:1` agrees (48773 KiB).

## Linear memory consumers
1. `engine/platform/ctr/bulk.c`: TLSF pool `linearAlloc(CAPACITY=56u<<20)` for allocations >= 64 KiB. Peak used 57338 KiB of 57344 KiB capacity — 6 KiB headroom (azahar44.log:17.798 and all three stress rounds; hardware43.log:263). `failures 0`.
2. `engine/app/ctr/main.c` headless GPU reserve: `linearMemAlign` per streamed payload; linear free drops 48765 -> 48100 KiB (~665 KiB held). `save_test` adds a transient 8 MB `linearAlloc`.
3. Free linear reserve available to a real GPU port: 48100 KiB steady-state.

## Regular heap
64 MB total; peak used 25351 KiB (stress rounds), 24203 KiB post-init, 11730 KiB post-shutdown — ~38.6 MB idle at peak (azahar44.log:99.257,106.438).

## Highest-value safe changes, ranked
1. `heaps.c`: cut `__ctru_heap_size` 64 -> 40 MB in the >=150 MB branch; linear gains +24 MB. Peak heap 25.4 MB leaves 15 MB (1.6x) margin. Risk: medium — `mallinfo.uordblks` misses fragmentation and long-session/menu growth is unmeasured.
2. `bulk.c`: shrink CAPACITY 56 -> 48 MB or back the pool from the heap. Peak 57338 KiB exceeds 48 MB, so ~9 MB spills through the silent malloc fallback (only double failure increments `failures`); stress.h's 512 KiB bulk-drift tolerance would not catch it. Risk: high. Pool is already at 99.99%.
3. `main.c` `save_test`: use `malloc` instead of `linearAlloc(8u<<20)`; frees 8 MB peak linear during save/load. Risk: low.

## Limits
No hardware or SD runs performed; figures come from azahar44.log (emulator) and hardware43.log (real N3DS, Test43), which agree within 15 KiB. Physics/nav resources are small (77 movable meshes, 53 KB; 9926 nav tris) and live in the bulk pool. Total commit is fixed (~170 MB): every MB given to linear comes out of the heap.
