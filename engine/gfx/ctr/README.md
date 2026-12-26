# New 3DS viewers

## Test 32: optional Primitive Engine face refinement

With Test 31 data, run `python engine/gfx/ctr/patches.py build/river/world31/actors31.bin build/river/world31/faces32.bin`.
Install both bin files in `sdmc:/3ds/Riverwood31/`. Build with
`wsl env RW_TEST=32 bash build/river/build24.sh`. Touch the lower screen
to cycle off (default), Catmull-Clark and Loop. The counter reports input
triangles on the nearest mapped face within 96 units in front of the camera.
Over 28 ms GPU time triggers a 90-frame pause.

`refine.g.pica` takes 33 indices per patch plus a count prefix. It refines
skinned positions in homogeneous clip space; UV and grayscale lighting
use linear interpolation. Open patch boundaries are pinned with midpoint
edges; valences above eight are pinned too. One pass only. The offline
selector assumes the bind space of the nine LE FaceGen heads.

For comparison build with `RW_PE_TEST=1 RW_TEST=32` and `capture`, then
run `build/river/pe32.ps1`. Each pose uses 45 timed frames per mode.
`--full` on patches.py includes the entire head. Azahar estimated ~5.1 ms
extra for full heads vs ~2.15 ms for 720 triangles. Both shaders have the
same input count and almost identical emulator timings despite different
output counts. Measure on hardware before treating this as a GPU budget.

## Test 31: Riverwood residents

Keep the Test 29 world at `sdmc:/3ds/Riverwood29/`. Generate the additional
pack with `wsl bash build/river/residents31.sh` and copy
`build/river/world31/actors31.bin` to `sdmc:/3ds/Riverwood31/actors31.bin`.
The `Residents` converter mode uses the local Skyrim LE Data directory.
The loader falls back to `npcs.bin` when the pack is absent. Check the boot
log for `Townsfolk loaded: 18 models 2 rigs` to confirm the new pack.

The first nine models follow dialogue order; the second nine are lower
detail versions for distances over 185 units. Both share 65 textures.
FaceGen geometry is transformed into bind space, FaceTint is baked into
diffuse, and exposed skin is matched to the neck. Outfits are selected
manually, not resolved from inventory.

Build the regular CIA with `wsl env RW_TEST=31 bash build/river/build24.sh`.
For two views per actor in Azahar, run
`wsl env RW_TEST=31 RW_PORTRAITS=1 bash build/river/build24.sh capture`,
then `powershell -ExecutionPolicy Bypass -File build/river/portraits.ps1 -Test 31`.
This capture poses each resident facing the camera. The comparison sheet
also needs the Test 30 portrait baseline. Use `RW_BORDER_TEST=1` instead
of `RW_PORTRAITS=1` for the standard streaming run.

## Test 30: DDS and LAND UV orientation

Uses `world29` without repacking. `surface.v.pica` applies `(u, 1-v)` to
models, NPCs and LAND whose rows were stored top-first. Sky, UI, water
and distant atlases supply their own PICA UVs. Build and capture as below
with `RW_TEST=30`, `-Test 30`, then run `python build/river/check28.py 30`
and `python build/river/compare24.py 30`. In Azahar the street cart wheel
at (309,170) changed from black to RGB(80,77,71); GPU 19.55 ms at 29.9 FPS.

## Test 29: textured ridges, camera haze and side-view interpolation

With the original unpacked `build/river/world`, Test 27 data and local LE
archives, generate the following in order. Never overwrite the linked
Test 27 files in place. New textures, anchors and atlas have distinct names.

```text
wsl env RW_TEST=29 bash build/river/visual24.sh
python tools/oskc/land_colour.py
python tools/oskc/ridges.py
python build/river/check26.py 29
python build/river/prepare27.py 29
python build/river/check_regions.py build/river/world29
wsl env RW_TEST=29 bash build/river/build24.sh
wsl env RW_TEST=29 RW_BORDER_TEST=1 bash build/river/build24.sh capture
```

Mount `build/river/world29` as `sdmc:/3ds/Riverwood29`. Run
`powershell -ExecutionPolicy Bypass -File build/river/capture24.ps1 -Test 29`,
`python build/river/check28.py 29` and `python build/river/compare29.py`.
The ridge shader combines a 1024² RGB565 LAND colour/lighting bake and
256² stone detail with distance haze. The 1024² RGBA4 atlas contains
1500 views of 60 models. The 16 perimeter views per model share a common
crop for interpolation; elevated views still use nearest sampling.
Azahar street 19.55 ms GPU, bridge 10.75 ms, 78,211 KiB linear free
on the street. Four activations 1/8/2/8 ms; cold walk max frame 100.28 ms.

## Test 28: reversible region streaming

Uses Test 27 data (`sdmc:/3ds/Riverwood27/`). Run the Test 26 build and
capture commands below with `RW_TEST=28` and `-Test 28`, then run
`python build/river/check28.py`. Capture walks north/south twice and enters
the inn. Test 27 with the first return added is archived in `capture280`.

The previous exterior takes the single neighbour slot, including collision,
floor, textures, open file, detail pages and cluster bounds. A new prediction,
entering a room or memory pressure evicts it. The cache is not a third
region. On a hit the active file cursor is invalidated so partial pages
resume at their actual loaded offset. Cold predictions may still stall
if the player reaches the boundary before preparation finishes.

Azahar: first north activation 1 ms; south/north/south cache hits 8/1/8 ms
with six restored pages and 74,080 KiB free linear memory. Test 27 south
waited 3016 ms plus 25 ms activation. Full-frame p95 over 126 frames per
walk: 50.14 ms cold, 33.43 ms cached; maximum 83.57/66.85 ms respectively.
These include logging and first-frame rendering, unlike activation time.

## Test 27: compact impostors and cluster culling

Run `python build/river/prepare27.py` on a complete Test 26 world. It links
the unchanged data, crops transparent padding and verifies all 900 frames
byte-for-byte after decoding `world27/oct27.bin`. The 1024x512 RGBA4 atlas
uses 1 MiB plus 7200 bytes of CPU metadata. Mount `world27` at
`sdmc:/3ds/Riverwood27` and use the Test 26 build/capture commands with
`RW_TEST=27`, `-Test 27` and `compare24.py 27`.

`cluster.h` builds CPU bounds for consecutive runs of 32 triangles in
validated detail and room buffers, after streaming, with a 2 ms budget.
Until bounds are available, the original whole draws remain active.
Azahar street: 85,164 -> 65,528 triangles, GPU 25.20 -> 19.55 ms,
CPU 7.88 -> 8.92 ms, 81,435 KiB linear free. Bridge GPU 10.74 ms.
North prefetch took 87 frames (one 27 FPS sample), activation 26 ms.
Compare fixed cameras only: the moving road capture depends on elapsed time.

## Test 26: world-space terrain and octahedral distant objects

`horizon.inc` draws a window of 80x80 quads from a 469x369 height field
derived from LAND at 1024-unit spacing. Heights use signed two-unit steps.
The renderer culls 8x8 blocks and reserves a separate depth range for the
far pass. The dome now has clouds only. Distant terrain is vertex-coloured,
without ground detail textures. The old near LAND and collision remain
separate. Rebuilding the window happens on first draw after a region change,
outside the logged activation time.

The host `Horizon` mode rasterizes 25 hemi-octahedral directions for each
of 16 vegetation and 20 architecture models from the local game archives.
The runtime bins 35,952 placements spatially and submits up to 512 cards
in two atlas batches. The nine most common selected pines use 64px views;
the rest use 32px. It selects a single nearest view, not blended views,
and handles placement yaw but not arbitrary tilt. `check26.py` verifies all
900 views and anchors the silhouettes to the coarse triangles. The model
selection is biased towards Riverwood, not a complete catalogue of Tamriel.

Run in order with the Test 25 world and Skyrim LE available:

```text
python build/river/prepare26.py
python tools/oskc/skyline.py build/river/world25 build/river/world26 --terrain
wsl env RW_TEST=26 bash build/river/visual24.sh
python build/river/check26.py
python build/river/check_regions.py build/river/world26
wsl env RW_TEST=26 bash build/river/build24.sh
wsl env RW_TEST=26 RW_BORDER_TEST=1 bash build/river/build24.sh capture
```

Mount `build/river/world26` as `sdmc:/3ds/Riverwood26` (shared source
files are hard links), then `powershell -ExecutionPolicy Bypass -File
build/river/capture24.ps1 -Test 26` and `python build/river/compare24.py 26`.
See `build/river/capture26/Riverwood-capture.txt` for frame and LOD counters.
Azahar street: 29.9 FPS after streaming, CPU/GPU 7.88/25.20 ms, 78,367 KiB
linear free. North crossing: 92 frames of prefetch, 25 ms activation.
Two elevated viewpoints 1800 units apart show the distant layer in motion.

## Test 25: Riverwood HD pilot

`RW_HD=1` with `RW_VISUAL=1` selects higher DDS mips in Riverwood. The
191 textures now have maximum dimensions 8 (1), 128 (86), 256 (88), 512
(16). The 512 LAND pages combine a five-ray static height-field shadow
map and a high-pass landscape detail layer at export time, with an edge
fade. This does not add a material pass or room lightmap UVs. Other regions
keep their existing texture sizes. The RGB565 panorama uses Tamriel LAND
heights from a fixed Riverwood viewpoint and procedural clouds. It is
displayed in r293 and r332 only. The optional water tile scrolls over
the existing water grid with depth tint, glints and a shoreline term.

From the project root (requires Test 23 packed world, Skyrim LE, devkitPro
and Python with numpy/Pillow):

```text
wsl bash build/river/visual25.sh
python build/river/merge24.py 25
python tools/oskc/skyline.py build/river/world23 build/river/world25
python build/river/check_regions.py build/river/world25
wsl env RW_TEST=25 bash build/river/build24.sh
wsl env RW_TEST=25 RW_BORDER_TEST=1 bash build/river/build24.sh capture
```

Mount `build/river/world25` as `sdmc:/3ds/Riverwood25` (hard-linked
world tree; replace files rather than editing in place). The runtime
also accepts older roots. Use `powershell -ExecutionPolicy Bypass -File
build/river/capture24.ps1 -Test 25` and `python build/river/compare24.py 25`
to compare with the saved Test 24 run.

Azahar capture, 178 MiB application mode: stable samples 29.9 FPS street,
bridge and inn. Street CPU/GPU 6.58/24.04 ms, bridge 4.02/14.19 ms, inn
3.59/21.38 ms. Street free linear 82,815 KiB vs 97,414 KiB. Scene running
5,335 ms vs 3,071 ms. r332 preloaded in 86 frames, swap 25 ms. These
measurements cover the northbound route; returning to the heavier r293
and real SD performance remain unverified.

## Test 24: lighting and colour pilot, 178 MiB CIA

`RW_VISUAL=1` enables the PC bake. Terrain and opaque objects use RGB565,
with bounded sharpening on opaque DDS mips and a small ordered dither.
Textures with any non-opaque source alpha retain the RGBA4 conversion.
The region header's `reserved[0]` identifies this variant; the upper 16 bits
of each width select the format. Both cold and prefetched reads support the
old raw and packed data. LZ4 HC changes only the host encoder.

The bake approximates sky occlusion from an eight-direction height horizon
and soft sunlight with three rays against opaque geometry. It cannot resolve
overhangs or moving shadows; it fades near the region edge. Interiors use
static LIGH attenuation. All use existing vertex colour fields. The sky,
hardware fog and common sun direction are renderer-wide.

Reproduce on this workstation:

1. `wsl bash build/river/visual24.sh` builds two regions using installed LE.
2. `python build/river/merge24.py` overlays the pair and six rooms on the
   packed Test 23 registry. `world24` uses hard links: replace files rather
   than editing them in place. `python build/river/check_regions.py build/river/world24`
   verifies 897 regions, 10,764 cells, 573 doors and 442 rooms.
3. Use `world24` as `sdmc:/3ds/Riverwood24/`. The loader falls back to
   Riverwood23, then Riverwood10 when the respective registry is absent.
4. `wsl bash build/river/build24.sh` builds the CIA. For the visual route,
   `wsl env RW_BORDER_TEST=1 bash build/river/build24.sh capture`, then
   `powershell -ExecutionPolicy Bypass -File build/river/capture24.ps1`
   and `python build/river/compare24.py`.

Azahar: 196 RGB565, 98 RGBA4 textures across r293/r332. Matching stationary
samples in Test 22 and 24: 29.9 FPS, GPU 24.04 ms street, 14.19 ms bridge,
21.38 ms inn. r332 ready after 85 frames, 7,605,438 bytes, swap 25 ms
(not total frame time). No hardware measurement yet.

## Test 23: compressed streaming

`tools/oskc/pack_regions.py` compresses individual textures, retaining raw
blocks if smaller, and verifies each decoded block. The initial world run
packed 81,862 textures in 897 files (12,361,006,768 -> 7,843,390,784 bytes).
The reader decodes into the final texture using a single 128 KiB scratch
buffer. The prediction survives brief stops; late crossings keep progress.
The floor buffers are allocated on demand and ownership transfers at swap.

## Test 22: lossless exterior detail cache

`reserve_page()` keeps the same six-page selection, hysteresis, stream chunks,
mesh validation and rendering. It now allocates exactly the selected detail
range when replacing a slot, after acquiring the frame. The 2304 KiB bound
is a file validation limit, not a reservation. The previous reservation was
13.5 MiB even for empty regions. Across 897 region headers, the largest sum
of six detail ranges is 6,981,840 bytes (payload only, excluding allocator
overhead); median 533,744 bytes. This does not shrink the separate room mesh.

Azahar, 178 MiB application mode, Test 21 vs 22, six pages loaded:

| Scene | Free linear KiB before / after | Draws / triangles (both) |
|---|---:|---:|
| Riverwood street | 85,968 / 94,470 | 150 / 81,208 |
| Bridge | 85,968 / 97,692 | 84 / 47,405 |

`python build/river/check_cache22.py build/river/capture22` compares raw BGR
frames with `build/river/baseline21` and produces `build/river/diff22.png`.
Animation uses elapsed time, so screenshots are not bit-identical: 276 changed
pixels on the street (NPCs), 78 on the bridge (water, max RGB delta 1).
Build the current version with `wsl bash build/river/build24.sh` or add `capture` for the scripted
run. Reuse the Test 20 external world files.

The neighbour loader also now reads collision data before textures, seeks
to the declared LAND/distant offsets, validates meshes against the incoming
texture table and flushes their GPU buffers.

## Whiterun Valley / Tamriel (Test 20: scalable region registry v2 + whole-world region build)

Test 20 makes the region pipeline scale from the 6-region test grid to the
**whole Tamriel worldspace**:

- **Registry v2 (`regions.bin`)**: 44-byte header (grid origin cells, cols,
  rows, cell_w/cell_h, entry/door offsets, door_total), fixed 40-byte entries
  (`file`, `cell_x/y`, `door_off/count`) and one flat door array. The runtime
  allocates it, maps `(cell_x,origin) -> region index` in an O(1) grid, and
  finds Riverwood by its cell origin `(4,-13)` instead of assuming region 0.
  Limits raised: `RW_MAX_REGIONS=4096`, `RW_TEXTURES=1536`, `RW_DRAWS=256`,
  `RW_ROOM_SIZE=56 MB`, `RW_ROOM_BLOB=8 MB`, room instances up to 8192.
- **Extractor**: `build_world()` takes inclusive cell bounds from
  `RW_BOUNDS="x0,y0,x1,y1"` or `RW_WORLD=1`; blocks of 3x4 cells with all 12
  cells present become `regions/rN.bin` (row-major, sequential index), partial
  edge blocks are skipped, regions with 0 cells or 0 doors are valid. Room
  overflow no longer aborts the run: the room is skipped, its doors are
  dropped and the region header's door table is rewritten. Page detail that
  exceeds the 2.25 MB slot or 256 draws is re-encoded with halved triangle
  budgets (5 attempts); `reduce()` decimates further while a texture group
  still exceeds 65,000 vertices.
- **Subset test** (`RW_BOUNDS="1,-17,12,-2"`): 16 regions / 192 cells,
  310,094,496 B of region files, 30 doors, 19 room files. With Riverwood at
  region index 5 (not 0) the capture passed: boot `Region 5 loaded`, switches
  5 -> 13 -> 14 -> 5 -> 9, 39 FPS windows, median 29.0, max 31.4, none > 33.
- **Whole-world build** (`RW_WORLD=1`, origin aligned to the Riverwood block:
  cells x -56..61, y -41..50, 40x23 region grid): **897 regions**, **10,764
  Tamriel cells** (96.3% of the 11,186 cells; dropped edge cells are the x=-57
  column and y=-43/-42 rows plus 23 partial blocks at x=61..63), **573 doors**,
  **442 room files**, region files 12,361,006,768 B, total data **16.67 GB**;
  build time **1109 s** (18.5 min), max RSS 885 MB. Only one interior was
  still too large for the 56 MB room cap and was dropped with its doors:
  NightcallerTemple01 (mesh 65,670,704 B). Riverwood stays one block and
  becomes **r293** (cells 4,-13, 191 textures, 7 doors; byte-identical to the
  Test 19 r0.bin, SHA-256 `418E25B0…57B8B`); PelagiaFarm is r371, the
  Honningbrew/Whiterun block r372, the road-north block r332.
- **Runtime against the world data**: `sdmc:/3ds/Riverwood10` was pointed at
  `build/river/world` via a directory junction (no second 16.7 GB copy).
  `build/river/boot-test20-world.txt`:
  `Region 293 loaded: r293.bin cells (4,-13) 191 textures 7 doors 88316 KiB
  linear free | 3359 ms`, `Scene running | 3660 ms`, 29.9 FPS steady.
  `build/river/capture-test20-world.txt` (39 FPS windows, min 5.3 on a room
  load, median 28.9, max 31.4, none > 33):
  `Region switch: 293 -> 371 (2842 ms)`, `371 -> 372 (2824 ms)`,
  `372 -> 293 (2875 ms)`, walk across the north border `293 -> 332
  (2691 ms)` with player xyz 24543 -35930 85. All Riverwood regression
  checks (3-quest journal, trade 300 -> 103, rent, item use, sleep, Sven/
  Ralof/Lucan hooks) and the Pelagia/Honningbrew interiors pass.
- Host checks: `check_regions.py build/river/world` -> `OK: 897 regions, 10764
  Tamriel cells, 573 doors, 442 room files, 12361006768 bytes in region
  files`; 6-region `check_regions.py` OK (1740-byte registry); `dlg-eval`,
  `journal-eval`, `check_walk` (13 waypoints / 0 blocked), `check_player`
  pass on the v2 build.

Artifacts: `build/river/Riverwood20.cia` (279,488 B, SHA-256
`264DCAAD…89F6D1`), capture CIA `build/river-check/Riverwood20c.cia`
(`544C73BF…0AA5BE`), world data `build/river/world/` (`regions.bin` 100,100 B,
SHA-256 `738508BA…9FB861`, 897 `regions/*.bin`, 442 `rooms/*.bin`,
`npcs.bin`, `dialogue.bin`, `journal.bin`), 6-region SD build in
`build/river/sd/3ds/Riverwood10/` and zips `Riverwood-test20*.zip`. The SD
card `D:` was not mounted during this step, so nothing was copied to it; copy
`build/river/Riverwood20.cia` to `D:\cias\` and the whole `build/river/world`
folder to `D:\3ds\Riverwood10\` (16.67 GB, delete the old `scene.bin`).

Limits: region switching is still synchronous (2.7-2.9 s pause in Azahar,
slower on real SD) and there is no neighbour prefetch yet; 3DSX memory mode
cannot hold a region (CIA 178 MB only); NPCs, dialogue, quests and journal
hooks remain Riverwood-only (9 NPCs), and there is still no combat. Real New
3DS hardware verification of the CIA is still pending (log `D:\Riverwood-boot.txt`).

## Whiterun Valley (Test 19: streamed regions, 6 x 12 cells, registry + region switching)

Test 19 replaces the fixed 60-cell scene with **streamed regions**. Every
region is a 3x4-cell block of Tamriel (12 cells = 48 LAND pages), packed into
its own file. `regions.bin` (43,248 bytes for 6 regions) stores the region
layout (2 x 3 regions, `cell_w=3`, `cell_h=4`) and copies of every region's
door table. The runtime keeps `rw_origin_x/rw_origin_y` (region origin in
world units) instead of compile-time `RW_X/RW_Y`; pages, floor map (walk
grid), collision terrain, water, doors and rooms all follow the loaded
region. A region may have zero doors (the road/field regions r1-r3 do).

| region | cells x | cells y | file bytes | textures | collision inst | doors / rooms |
|---|---|---|---|---|---|---|
| r0 | 4..6 | -13..-10 | 28,246,480 | 191 | 720 | 7 doors: Riverwood Trader x2, Sven, Sleeping Giant Inn, Gerdur, Alvor, Faendal (room00..05) |
| r1 | 7..9 | -13..-10 | 10,945,040 | 56 | 73 | 0 |
| r2 | 4..6 | -9..-6 | 21,811,744 | 103 | 539 | 0 |
| r3 | 7..9 | -9..-6 | 17,429,664 | 90 | 282 | 0 |
| r4 | 4..6 | -5..-2 | 24,747,072 | 193 | 651 | 2 doors/2 rooms: WhiterunStables (r4room00), PelagiaFarm (r4room01) |
| r5 | 7..9 | -5..-2 | 24,544,464 | 215 | 538 | 4 doors/4 rooms: HonningbrewMeadery03/01, ChillfurrowFarm, BattleBornFarm (r5room00..03) |

Six regions cover **72 Tamriel cells** (127,724,464 bytes total in region
files) and load one at a time, so the resident memory returns to the Test 17
level: **87,884 KiB linear free** after `Region 0 loaded: r0.bin` (Test 18
left 46,867 KiB). Startup dropped from 12.6 s to **3.66 s** (`Scene running`)
in Azahar. The extractor builds all 6 regions + 12 rooms in ~13 s.

- **Region switching:** `region_cross_target()` watches the region edge
  (140-unit margin). When the player moves outward across the margin the
  main loop streams the neighbour region in (`switch_region`), keeps the
  player's world position (clamped 24 units inside the new region), restores
  the `OskPlayer`, rebuilds water waves and re-allocates the 6 detail slots.
  Walking north from the Riverwood bridge crosses region 0 -> 2 by actual
  physics movement (`Region switch: 0 -> 2 (r2.bin, cells 4,-9, 2691 ms)`,
  player xyz 24543 -35930 85). Switching to a non-existent neighbour clamps
  the player to the region bounds.
- **New interiors:** besides the Test 18 rooms, regions 4 and 5 add three
  more ESM interiors: WhiterunStables (41,346 tris), ChillfurrowFarm (44,176
  tris) and BattleBornFarm (31,221 tris).
- **Capture-only helpers** (`debug_view_door*`, `debug_look`, `debug_enter_room`)
  resolve doors through the registry, so named teleports load the target
  region first (`find_door_named`). `debug_walk_frames` injects synthetic
  circle input for the border walk test. NPC simulation is skipped outside
  region 0 (the nine Riverwood NPCs still live there).

Evidence (`build/river/boot-test19-cia.txt`, `build/river/capture-test19.txt`,
`build/river/regions-check-test19.txt`):
```
Region 0 loaded: r0.bin cells (4,-13) 191 textures 7 doors 87884 KiB linear free | 3359 ms
Scene running | 3660 ms
29.9 fps CPU 5.79 GPU 24.04 max 34 draws 150 tris 81208 pages 6 swaps 6 ... | 7956 ms
...
Region switch: 0 -> 4 (r4.bin, cells 4,-5, 2842 ms) | 121040 ms
Region switch: 4 -> 5 (r5.bin, cells 7,-5, 2824 ms) | 129631 ms
Region switch: 5 -> 0 (r0.bin, cells 4,-13, 2875 ms) | 152763 ms
Region switch: 0 -> 2 (r2.bin, cells 4,-9, 2691 ms) | 158680 ms
29.9 fps CPU 1.88 GPU 18.48 max 34 draws 96 tris 62232 pages 6 swaps 97 xyz 24543 -35930 85 ...
```
Capture: 39 FPS windows, min 5.3 (one room-load hitch), median 29.0, max
31.4, none above 33 FPS. All Riverwood regression interactions, all rooms
(PelagiaFarm, HonningbrewMeadery01/03) and the region-2 border walk pass.
Screenshots: `build/river/t19-road-r0.png`, `t19-road-r2.png`,
`t19-r2-south.png`; `t18-*.png` were regenerated from the same region build.
Host tests: `dlg-eval-test.txt` and `journal-eval-test.txt` pass; `check_walk`
on `regions/r0.bin` = 13 waypoints, 0 blocked; `check_player` passes on the
region layout (rooms room00..05, jump 50.9, sprint 447.1, swimming); the
`check_regions.py` validator confirms 6 regions, 72 unique cells, origins,
detail pages (max 1,431,152 B / 39 draws), zero-door regions and all room
files present.

Limits: region switching is synchronous (2.7-2.9 s pause in Azahar, likely
slower on real SD) and there is no prefetch of the next region; only the
6-region (72-cell) grid is packed, so the rest of Tamriel (11,115 cells)
still needs the same region pipeline at world scale, and NPCs/dialogue/
combat are still Riverwood-only. 3DSX (98 MB) still cannot hold a region;
use the 178 MB CIA (`build/river/Riverwood19.cia`).

## Whiterun Valley (Test 18: 60 exterior cells, 9 rooms, 493 textures, 178 MB CIA)

Test 18 grows the exterior grid from 12 Riverwood cells to **60 cells**
(Tamriel cells x 4..9, y -13..-4: Riverwood, RiverwoodPath, the road north,
Pelagia Farm, Honningbrew Meadery, the Whiterun outskirts). `scene.bin` is
now **101,442,576 bytes** with **240 LAND pages** (12 x 20), **5,084 models**,
**445 tree meshes**, **493 textures** (up from 191), **10 doors**, **9 rooms**
and 2,317 exterior collision instances (2,560,096 bytes of collision blob).
The sample pack takes 9.7 s and 753 MB RAM on the desktop.

- Riverwood's six interiors keep `room00.bin`..`room05.bin` (pre-registered
  in the extractor); new cells add `room06.bin` HonningbrewMeadery03
  (52,153 tris, 3.80 MB mesh), `room07.bin` HonningbrewMeadery01 (182,470
  tris, 12.42 MB mesh, 75 draws, 647 collision instances) and `room08.bin`
  PelagiaFarm (34,106 tris, 2.50 MB mesh). Room meshes whose texture group
  exceeds 65,535 vertices are split into compact 16-bit-index draws
  (`encode_mesh_chunks`), which is what makes room07 packable.
- Water is now per page: 48 wet pages carry six different water heights
  (-4700, -4500, -3750, -2450, -1280, -250). Each page builds its wave grid
  and physics water plane at its own height; the old single-water-height
  load check is gone.
- Runtime limits raised: floor map 12 x 20 pages (1280 x 2560 walk grid),
  collision cells `(RW_COLS/2)*(RW_ROWS/2)` = 60, exterior collision cap
  8,192 instances / 32 MB, `RW_TEXTURES` 1024, `RW_DOORS` 64. The
  "fell out of the world" reset threshold moved from Z < -2000 to Z < -12000
  because the Whiterun valley floor sits near Z -4000..-4500.
- Capture helpers address doors by name (`find_door_named`) instead of
  hardcoded indices; the legacy door tour teleports by name as well.

Azahar CIA run (`build/river/boot-test18-cia.txt`, extracted CXI from
`Riverwood18.cia`, SD data `sdmc:/3ds/Riverwood10/`):
```
Whiterun Valley test 18 (60 cells, 9 rooms, 30 FPS) | 67 ms
Memory type 7: app 182272 KiB, sys 47104 KiB, base 32768 KiB | 101 ms
Loading collision | 1605 ms
Loading diffuse maps | 2157 ms
Loading LAND and distant meshes | 8926 ms
...
Journal loaded: 177 quests 654 logs 8 items 8 stock 3 misc, gold 300 | 12252 ms
LAND + distant meshes | 12352 ms
Starting textures | 12436 ms
Scene running | 12569 ms
23.3 fps ... pages 0 ... | 12853 ms
27.0 fps ... pages 1 ... swaps 1 ... | 13372 ms
...
29.9 fps CPU 6.30 GPU 26.43 max 34 draws 164 tris 89418 pages 6 swaps 6 ... | 16948 ms
```
Linear heap: 106,265 KiB free at start, 73,136 after diffuse maps, 46,867 KiB
free once the scene is running (Test 17 left 87,588 KiB). The first window
is 23.3 FPS while the six detail slots fill, then 27.0-27.9, then 29.9 FPS
steady state.

Capture (`build/river/capture-test18.txt`, 152 log lines, screenshots in
`build/river/t18-*.png`) replays the full Riverwood regression (journal, 3
quests, trade, rent, item use, sleep, Sven/Ralof/Lucan hooks: all unchanged)
and then visits the new region:
`Outside Sleeping Giant Inn` -> Pelagia vista -> `Entered PelagiaFarm` ->
`Outside PelagiaFarm` -> Honningbrew vista -> `Entered HonningbrewMeadery01`
-> `Outside HonningbrewMeadery01` -> Honningbrew cellar door -> `Entered
HonningbrewMeadery03` -> `Outside HonningbrewMeadery03` -> two valley
viewpoints. 37 FPS windows: min 5.3 (one room-load hitch), median 27.9,
max 31.4, none above 33 FPS.

The capture build is a CIA too (`build/river-check/Riverwood18c.cia`, run
as extracted CXI) because the 3DSX memory mode (98 MB app, 32 MB linear)
cannot hold 493 textures plus the larger floor/collision data: the 3DSX
build now stops at `Loading diffuse maps` / `Load failed`. Use the CIA
(178 MB, Memory type 7) for Test 18 and later.

Host tests: `dlg-eval-test.txt` and `journal-eval-test.txt` pass unchanged;
`check_walk` finds 13 waypoints / 0 blocked segments on the Riverwood route;
`check_player` loads the 60-cell scene, checks rooms 00..08 (including the
new PelagiaFarm, HonningbrewMeadery01/03 door spawns, jump 50.9, sprint
447.1, swimming 16896 -45568 -346).

Limits: the exterior is still one statically converted 60-cell grid, not
streamed Tamriel (11,187 exterior cells exist in Skyrim.esm); all textures
are loaded eagerly at startup, so startup I/O grows with the grid; doors
outside the 60 cells and NPCs/dialogue beyond the nine Riverwood NPCs are
not present yet.

## Riverwood (Test 17: 177-quest journal, item use/spell learning, rented-room sleep)

Run in Linux or WSL with the SDK described below:

```sh
bash engine/gfx/ctr/build.sh "/path/to/Skyrim/Data" Riverwood
APP=Riverwood bash engine/gfx/ctr/build.sh  # rebuild against existing data
gcc -O2 engine/gfx/ctr/check_walk.c -lm -o build/river/check
build/river/check build/river/romfs/regions/r0.bin bench/routes/riverwood_walk.route
gcc -O2 -Iengine -Ishared/include engine/gfx/ctr/check_player.c \
    engine/game/{player,collision,settings}.c -lm -o build/river/check_player
build/river/check_player build/river/romfs
python build/river/check_regions.py
```

Copy `build/river/sd/3ds/Riverwood10/` (`regions.bin`, `regions/`, `rooms/`,
`npcs.bin`, `dialogue.bin`, `journal.bin`) to `sdmc:/3ds/Riverwood10/`. Data
files take precedence over any RomFS copy; the `.3dsx` is only useful in
178 MB-capable loaders because the 3DSX memory mode cannot hold a region. The viewer keeps `scene.bin` open for streaming: exit
before replacing it. The startup and timing log is `sdmc:/Riverwood-boot.txt`.
Frames are paced to a fixed 30 Hz by waiting for two measured VBlanks. FPS
includes streaming overhead. `streamMax` is the longest streaming step in
the sample window in milliseconds; it overlaps GPU processing, so do not sum
it with GPU time. Compare stationary readings when the counter has reached 6/6.

The New 3DS CIA build in `build/river/Riverwood11.cia` uses a custom RSF
(`build/river/riverwood10.rsf`) with `SystemMode: dev1`, `SystemModeExt: 178MB`,
`CpuSpeed: 804MHz`, `EnableL2Cache: true`, a 128 KiB stack and 178 MB extended
application memory. `engine/gfx/ctr/heaps.c` overrides libctru's heap split:
in extended mode it requests a 64 MB application heap and gives the remainder
(up to 120 MB) to the linear heap, because libctru's default ~146 MB heap
request exceeds the 128 MB heap VA window. The CIA expects the same external
`sdmc:/3ds/Riverwood10/` data. It was installed and launched in Azahar:
`Memory type 7: app 182272 KiB` (178 MB) with 113085 KiB linear free at
startup and 89784 KiB after loading the exterior, holding ~29.9 FPS. The
normal 3DSX still selects the 64/96 MB split (7892 KiB linear free outside).

Test 12 adds four animated townsfolk in the exterior: two farm-clothed
villagers and two iron-armoured guards. The converter compiles the Skyrim
humanoid `skeleton.hkx`, `male/mt_idle.hkx` and `male/mt_walkforward.hkx`
into OSKS/OSKA payloads, combines body/head/hands/feet/outfit NIF skins into
border-locked simplified meshes, and writes `npcs.bin` (344 KiB, 10 additional
128px textures in `scene.bin`). At runtime `engine/anim/anim.c` samples idle
and walk clips, the 3DS CPU skins up to four visible characters into a
double-buffered linear vertex pool (GPU reads the previous submitted frame's
slice), and the existing textured shader draws them. Each NPC patrols between
two street waypoints, pauses idle, turns and walks back; characters beyond
1600 units are culled.

Test 13 extends the rig format to two skeletons (`RW_NPC_RIGS = 2`): the male
skeleton/clips from Test 12 plus `character assets female/skeleton_female.hkx`
and `female/mt_idle.hkx` / `female/mt_walkforward.hkx`. A female farm-clothed
model (`woman`, 2146 verts / 2297 tris) uses the female rig; `npcs.bin` is
518,584 bytes with three models and two rigs (191 textures total in scene.bin).
Six NPCs now live in Riverwood:
four male villagers/guards plus a stationary female trader at the stall and a
walking woman on the main street. Patrol endpoints have separate dwell times
(schedule), stationary NPCs hold their post, and the player is pushed out of
any NPC's 18-unit radius during exterior walking. Distant characters are
culled beyond 900 units so the 30 FPS cap holds.

In Azahar, with the villager and stationary woman visible from the main
street, the exterior runs at 30.9-32.8 FPS (CPU 6.2 ms, GPU 24.0 ms, 150
draws, 81,208 triangles) with 6401 KiB linear free in the 3DSX build. The
extended-memory CIA run (`Riverwood13.cia`, extracted CXI launched in Azahar)
reports `Memory type 7: app 182272 KiB`, `Townsfolk loaded: 3 models 2 rigs`,
88241 KiB linear free after the exterior loads, and 30.9-32.8 FPS with the
same draw/triangle counts. NPCs are still visual plus simple push collision:
no dialogue, combat, or per-NPC collision with static world navigation yet.

Test 14 adds an interactive dialogue layer built from real `Skyrim.esm`
records. `osk-ctr` now writes `dialogue.bin` (9,715 bytes: 6 named Riverwood
residents, 29 DIAL topics, 24 greeting INFOs, 29 response INFOs, 8,307 text
bytes) from `Skyrim.esm` and its Russian string tables. Alvor, Ralof, Sven,
Faendal, Camilla Valerius and Gerdur each use their ESM `NPC_` name, Riverwood
`HELO` greeting lines (generic voice-type hellos for Ralof), and topic prompts
/ responses taken from `DIAL.FULL` and `INFO.NAM1` (`DialogueRiverwoodBackgroundTopic`,
`MQ102ACivilWarTopic`, `DialogueRiverwoodDragons`, `FreeformRiverwood01*`, ...).
Text remains Windows-1251; the renderer draws it with a 256-glyph DejaVu Sans
atlas (16x16 cells, 256x256 PICA200 RGBA8 texture, 4-bit alpha source generated
by `tools/gen_font.py`). UI quads use `Mtx_OrthoTilt` because the top-screen
framebuffer is rotated 90 degrees.

Walking within 140 units of a resident shows `A: Поговорить — <имя>`; A opens
the dialogue overlay and freezes player movement and all NPC updates. The
capture run injects look/jump inputs during conversations to verify the pause
and logs `Talk end: player moved 0.00, npc moved 0.00` for both Alvor and
Gerdur. A advances greetings; D-pad Up/Down scrolls the topic menu (Gerdur has
8 topics), A picks a topic, replies wrap and paginate 7 lines per page, A
advances/returns to the topic list and B leaves. Door prompts still take
priority when both are in range.

Azahar Test 14 results: the 3DSX logs `Dialogues loaded: 6 NPCs 29 topics 24
greetings`; linear free after loading is 5,969 KiB (font atlas, UI vertex
buffers and render targets add about 432 KiB). Capture evidence is in
`build/river/capture-test14.txt` and `build/river/t14/*.png` (prompt, greeting,
menu, paged replies, Gerdur menu/reply, post-dialogue). The extended-memory CIA
(`build/river/Riverwood14.cia`, extracted CXI launched in Azahar) logs
`Memory type 7: app 182272 KiB`, the same dialogue load line, 87,769 KiB linear
free after loading, and 30.9-32.8 FPS on the Riverwood exterior (CPU 5.8 ms,
GPU 24.0 ms, 150 draws, 81,208 triangles with two NPCs visible). Dialogue is
still local to Riverwood and has no quest-condition gating, voice audio,
faction/trade checks or lip-sync; the same `dialogue.bin` mechanism is the
base for extending conversations to interiors and other settlements.

Test 15 upgrades `dialogue.bin` to v2 (15,359 bytes: 9 NPCs, 42 topics,
36 greetings, 42 responses, 97 CTDA conditions, 68 faction entries, 10 quests,
1 global) and adds the shared evaluator `engine/gfx/ctr/talk_eval.h`. Every
topic carries the real DIAL + INFO conditions from Skyrim.esm; each speaker
carries NPC_ form id, voice type, race, sex, main cell and faction list.
Evaluated functions: GetIsID, GetInFaction, GetFactionRank, GetIsVoiceType,
GetIsSex, GetPCIsSex, GetPCIsRace, GetInCell, GetDead, GetItemCount, GetGold,
GetTalkedToPC, GetStage, GetStageDone, GetQuestRunning and GetGlobalValue,
with Skyrim's OR-before-AND grouping. Alias/Papyrus-variable/inventory-reference/
location functions not modelled yet are ignored (true) rather than hiding lines.
Initial state after Helgen: MQ101 stage 250 done, MQ102B stages 22 and 50 done,
all other quests at stage 0; the player is a male Nord with 0 gold. Three
dialogue outcomes advance real quest state: Sven/Faendal's A Lovely Letter
intro sets FreeformRiverwood01 stage 10 (hides that intro on the next talk),
Ralof's join-Stormcloaks line sets MQ102B stage 23 (hides the line, 6/6 -> 5/6
topics), Lucan's Golden Claw offer sets MS13 stage 10 (unlocks Camilla's escort
topic, 2/3 -> 3/3). `<Global=RoomCost>` is substituted in text ("10 gold").

Interior residents are drawn and animated with the same CPU skinning in
room-local coordinates: Orgnar and Delphine in Sleeping Giant Inn (room02),
Lucan Valerius in Riverwood Trader (room00, main floor). Walking near them
inside shows the prompt (doors still win when within 180 units), talking freezes
all NPCs, and simple capsule push collision works indoors too.

Host verification: `build/river/test_dlg_eval build/river/romfs/dialogue.bin`
prints initial topic counts [4,6,4,4,2,8,4,4,2] for Alvor..Lucan and asserts
race/faction/cell/global/stage gating (full log: `build/river/dlg-eval-test.txt`).
Azahar capture (`build/river/capture-test15.txt`, screenshots in
`build/river/t15/rw15-*.png` and `build/river/t15-*.png`):
Talk menu Orgnar 4/6, Delphine 4/5, Lucan 2/2, Ralof 6/6 -> Quest stage
MQ102B -> 23 -> Ralof 5/6; Quest stage MS13 -> 10; all Talk end lines still
report player/npc moved 0.00. The 3DSX logs `Dialogues loaded: 9 NPCs 42 topics
36 greetings 97 conds 10 quests 1 globals (MQ101=250 MQ102B=22,50)` with
5,964 KiB linear free. CIA `Riverwood15.cia` (extracted CXI in Azahar) logs
`Memory type 7: app 182272 KiB`, the same dialogue line, 87,744 KiB linear free
after loading and 29.9 FPS at steady state (CPU 5.9 ms, GPU 24.0 ms, 150 draws,
81,208 triangles).

Pacing fix in Test 15: `pace_30()` passed tick deltas to `svcSleepThread`
which takes nanoseconds, so light interior scenes previously ran at ~50-60 FPS.
Sleep durations are now converted from 268 MHz ticks to ns. Steady-state
windows are 27.0-31.4 FPS both outside and inside the inn/trader; the only
sub-10 window is a one-off 502 ms room-load hitch when entering a house from SD.

Test 16 adds `journal.bin` (2,394 bytes: 3 quests, 13 journal logs, 8 items,
8 merchant stock rows, 3 rent texts) and shared arithmetic in
`engine/gfx/ctr/journal_eval.h`. Journal texts are extracted from real
`QUST` records (`MQ102` Before the Storm stage 10/20/30/100/110/160, the
Ralof branch is chosen by its MQ102B condition; `FreeformRiverwood01` Sven
stage 10 and Faendal stage 110 objectives; `MS13` stages 10/12/100/110/200).
Lucan's stock comes from the concrete items in his ESM cell chest
`MerchantRiverwoodTraderChest`: Cure Disease 79, Clairvoyance 50, Lesser Ward
45, Fury 43, Frostbite 47, Oakflesh 44, Raise Zombie 49, Blue Mage Robes 5
gold (leveled-list entries are skipped). The player starts with 100 gold.

Gameplay additions:
- Tapping L (release without SELECT; L+SELECT stays the door shortcut) opens
  the journal overlay: "Журнал", gold, active quest list, latest ESM stage
  text, D-pad Up/Down to switch quests, L/B to close. Initial journal has
  Before the Storm (stage 10); MS13 appears after Lucan's offer, A Lovely
  Letter after Sven/Faendal's intro (Sven stage 10 vs Faendal stage 110).
- Dialogue and trade headers show current gold. Delphine's rent topic costs
  10 gold and picks the real ESM responses for success ("Конечно. Она твоя на
  день."), already rented, or not enough gold; repeated rent is free.
- Lucan's menu has a third entry "Торговля: купить или продать". The trade
  overlay lists stock with prices (X switches to sell mode at value/3, min 1),
  A buys/sells, B closes; stock, inventory and gold update immediately.
- Faendal's A Lovely Letter hook now advances the Faendal branch stage 110;
  Sven's advances stage 10.

Host verification (`build/river/journal-eval-test.txt`):
```
journal.bin: 3 quests, 13 logs, 8 items, 8 stock, 3 misc, 1786 text bytes
MQ102 stage 10 journal text: 115 bytes (latest log stage 10) OK
FreeformRiverwood01 Sven branch: stage 10, 78 bytes, 1 line break OK
FreeformRiverwood01 Faendal branch: stage 110 selected OK
MS13 journal advances stage 10 -> 12 -> 100 OK
buy CureDisease: 100 -> 21 gold, stock 1 -> 0; blocked second buy and 50-gold tome
sell CureDisease: 21 -> 47 gold (+26), stock restored
buy/sell mage robes: 47 -> 42 -> 43 gold (min 1 sell price) OK
rent room: 100 -> 90 gold; already-rented and insufficient-gold paths OK
journal / inventory / trade evaluator test OK (all assertions passed)
```
`build/river/dlg-eval-test.txt` still passes all dialogue condition assertions
(initial topic counts [4,6,4,4,2,8,4,4,2]).

Azahar capture (`build/river/capture-test16.txt`, screenshots
`build/river/t15/rw16-*.png` plus refreshed `rw15-*.png`):
Journal open 1 active quest gold 100 -> Gerdur 8/8, Orgnar 4/6 ->
Rent room: paid 10 gold, gold now 90 -> Lucan 3/3 -> Trade open stock 8 gold 90
-> Trade bought ae723 -79 gold now 11 -> Trade mode sell (1 items) ->
Trade sold ae723 +26 gold now 37 -> Trade close gold 37 -> Lucan MS13 ->
Ralof 6/6 -> MQ102B 23 -> 5/6 -> Journal open 2 active quests gold 37 ->
Sven 4/4 -> FreeformRiverwood01 stage 10 -> Journal open 3 active quests
gold 37. All Talk end lines report player/npc moved 0.00.
Steady-state 30 FPS pacing holds outside and inside: capture windows
27.0-31.4 FPS (no window above 33; one 5.3 FPS / 502 ms room-load hitch),
3DSX after load 5,961 KiB linear free, boot steady 29.9 FPS. CIA
`Riverwood16.cia` (extracted CXI in Azahar) reports `Memory type 7: app
182272 KiB`, 9 NPCs / journal loaded, 87,729 KiB linear free after loading,
and 29.9 FPS steady state. Journal/log extraction for other quests, item
use/equipping, spell learning, potion effects and full merchant leveled lists
are not implemented yet.

Test 17 expands `journal.bin` to 122,346 bytes: **177 quests / 654 stage logs**
(174 generic quests with 641 logs extracted from QUST `FULL` + `CNAM` stage
texts, skipping `<Alias=...>` placeholders; special branch handling is kept
for MQ102, FreeformRiverwood01 and MS13; MQ101/MQ103/MQ106/CW02B/DB01 etc. are
now present), plus the same 8 items, 8 stock rows and 3 rent texts
(109,870 text bytes). The player starts with 300 gold. Item flags now
distinguish spell tomes, apparel and potions.

- **Inventory tab (X in the journal):** lists owned items with counts,
  `A` uses the selected item. Cure Disease potion is consumed and marks
  diseases cured; a spell tome is consumed and adds the spell to known spells
  (shown as "Изучено: ..."); mage robes toggle equipped (" надето"). The
  journal header now shows day/time and gold.
- **Sleep in the rented room:** the rented bed is `CommonBed01L` at
  (-700.4, -828.7) in Sleeping Giant Inn. Walking near it shows "A: Спать".
  With an active rent, sleeping consumes the rent, advances day 1 10:00 ->
  day 2 08:00 and shows the sleep panel; without rent the panel says
  "Сначала снимите комнату у Дельфины.".
- Trade, rent and quest hooks from Test 16 remain; the capture now buys Cure
  Disease, sells it, rebuys it, buys Clairvoyance and mage robes
  (290 -> 211 -> 237 -> 158 -> 108 -> 103 gold), then consumes/learns/equips
  them in the inventory tab and sleeps in the inn.

Host tests (`build/river/journal-eval-test.txt`):
```
journal.bin: 177 quests, 654 logs, 8 items, 8 stock, 3 misc, 109870 text bytes
...
potion: bought 300 -> 221, used -> consumed, diseases_cured=1, second use blocked OK
spell tome: bought 221 -> 171, read -> learned (known spells=1), re-read not consumed OK
apparel: equipped and unequipped without consuming OK
journal / inventory / trade evaluator test OK (all assertions passed)
```
Capture (`build/river/capture-test17.txt`, screenshots `build/river/t17-*.png`):
`Journal open: 1 active quests, gold 300, day 1 10:00`; rent 290; trade 290 ->
211 -> 237 -> 158 -> 108 -> 103; `Journal open: 2 active quests, gold 103`;
`Menu tab: inventory`; `Use item: ae723 potion consumed, diseases cured`;
`Use item: ff7d1 spell tome learned (1 known)`; `Use item: d1f3b equipped`;
`Use item: d1f3b unequipped`; Sven FreeformRiverwood01 stage 10;
`Journal open: 3 active quests, gold 103`; `Slept: day 2 08:00, rent consumed,
rested`; `Sleep denied: room not rented`. 3DSX logs `Journal loaded: 177
quests 654 logs 8 items 8 stock 3 misc, gold 300` with 5,844 KiB linear free.
CIA `Riverwood17.cia` (extracted CXI in Azahar) logs `Memory type 7: app
182272 KiB`, 87,588 KiB linear free after loading, 29.9 FPS steady state.
Capture pacing windows span 27.0-31.4 FPS with no window above 33 FPS (one
5.3 FPS / 502 ms room-load hitch). Other quests still use generic first/NPC-
branch logs without full condition selection, objectives are not extracted
for generic quests, item use has no spell effects/gameplay besides learning
and equipping, and sleep only advances a local clock.

New 3DS hardware logs, informal runs (routes and fog settings varied):

| Build | Logged windows | Median FPS | Lowest window FPS | Longest logged frame |
|---|---:|---:|---:|---:|
| 7b | 42 | 42.15 | 30.7 | 85 ms |
| 8 | 33 | 60.0 | 47.3 | 40 ms |

Test 8 logged 31 of 33 windows at 50 FPS or higher, with textures and
ripples enabled throughout. Both windows below 50 had all six slots ready,
no streaming time, and GPU times over 18 ms. No queue timeouts or failed
reads were logged. FPS counts submitted frames, not display refreshes.

Test 10 was tested on New 3DS hardware (`build/river/hardware-test10.txt`):
53 logged windows, no load failures or queue timeouts. The tester entered and
left Alvor's House and Riverwood Trader; those two rooms and the exterior were
exercised. Outside steady windows were 50.7-96.3 FPS (median 61.8, GPU median
14.18 ms); inside they were 120.3-216.7 FPS (median 147.8, GPU median 5.26 ms).
Linear memory was 7892 KiB free outside and 20056/20195 KiB inside. The counter
is uncapped, so interior values above 60 are submitted frames, not visible LCD
refreshes; VBlank pacing and power use are not implemented yet.

Test 11 applies the requested fixed 30 FPS cap and 178 MB CIA memory mode.
Azahar logs for the capped 3DSX/CXI show 29.0-29.9 FPS steady windows, with the
first startup window at 23.5 FPS. The extended-memory test log is saved as
`build/river/capture-test11-cia.txt`. Hardware verification of the capped CIA
is still pending.

Circle Pad moves, C-stick or D-pad looks around, R jumps, hold X to sprint.
B switches between walking and flight in the exterior (L/R change altitude).
A at a building door enters that interior; inside, A at its exit door returns
to Riverwood. Away from a door, A resets to the main street. SELECT goes to
the bridge. L+SELECT teleports to the Sleeping Giant Inn door outside;
R+SELECT cycles to the next building door. Y toggles textures, ZL fog, ZR
water ripples. START exits. The log records every room entry and exit.

Test 10 implements all six accessible Riverwood interiors and all seven door
links from the ESM `XTEL` records: Sleeping Giant Inn, Riverwood Trader (two
doors and two interior exits), Sven's House, Gerdur's House, Alvor's House
and Faendal's House. `scene.bin` holds the exterior, exterior collision,
shared textures and door table. Each interior is a self-contained
`rooms/roomNN.bin` with its mesh and static Havok collision. On entry the six
exterior detail slots are released, the room is loaded, and the Scene uses the
interior collision world. On exit the room is freed and the exterior slots
are re-allocated. In Azahar the 3DSX build has about 7.9 MiB linear memory
free outside; inside rooms have about 17-21 MiB. The 178 MB CIA build has about
87.7 MiB linear free outside at startup. `scene.bin` is 27.7 MB and the six
rooms total 10.6 MB.

Room triangle counts: Trader 29,250, Sven 18,303, Inn 78,430, Gerdur 34,961,
Alvor 31,809, Faendal 19,063. Interiors keep border-locked simplification so
modular walls and roofs meet without gaps. A full Azahar capture entered and
left all seven door links with no load failures or queue timeouts; outside
readings were about 38-59 FPS and interiors 47-98 FPS before the Test 11
30 FPS cap (capture stalls excluded from the sustained rooms). These are
emulator readings, not hardware results.

The packer reads Tamriel cells X=4..6, Y=-13..-10. Each LAND quadrant has a
baked diffuse texture, resident simplified meshes, and a detail range. Six
streaming slots read up to 64 KiB per frame. An incomplete slot is reserved
after GPU completion and excluded from the following draw list. Reads overlap
the submitted frame. Distant LAND keeps full-resolution borders and uses a
coarser interior beyond 3600 units. Dry river quads are omitted. The water
pass uses a fixed plane with view-dependent tint and animated highlights
instead of a second scene render. The older walk grid remains for flight
reset and bridge shortcuts; player movement uses the collision world.

Only these Riverwood interiors are loaded. Other worldspaces, NPCs, dynamic
physics objects, detailed player animation, dialogue, combat and quests are
not included. Transitions are immediate rather than faded.

For emulator-only verification set `APP=Riverwood RW_CAPTURE=1` when
rebuilding. `build/river-check/` contains the test executable that visits the
bridge, the inn (including an upward roof view) and every other door, dumps
top-screen frames (400x240 BGR: street, bridge, inn, roof, Gerdur, Alvor,
Trader upper door, Faendal, Trader main door, Sven), records
`Riverwood-capture.txt` and exits. Do not install that binary for play.

## Interior (Test 6)

Standalone Citro3D target. Uses OpenSK's host readers and placement math, but
does not yet consume the engine's live render queue. Builds one static interior
from the base Skyrim (2011) archives. No mods, actors, collision, particle
effects, gameplay or exterior streaming. The free camera starts near the first
teleport door; interiors with no door start at the origin.

From the repository root in Linux/WSL, install g++, zlib development headers,
devkitARM, libctru, Citro3D and devkitPro's 3DS tools. Set `DEVKITPRO` if the
SDK isn't under `/opt/devkitpro`. Use a checkout with LF shell scripts.

```sh
bash engine/gfx/ctr/build.sh "/path/to/Skyrim/Data" RiverwoodSleepingGiantInn
# Rebuild only the renderer, reusing the last scene:
bash engine/gfx/ctr/build.sh
```

Open `build/ctr/OpenSK.3dsx` in Azahar (embedded RomFS) or copy the contents of
`build/ctr/sd/` to the SD root for Homebrew Launcher. The latter uses a small
`3ds/OpenSK/OpenSK.3dsx` and separate `3ds/OpenSK/scene.bin`. Both builds
prefer that SD scene if present. Keep converted data under the ignored build directory.
The top screen turns blue during loading. `sdmc:/OpenSK-boot.txt` records the
last startup checkpoints, resetting on each run if the SD is writable.

Circle Pad moves; C-stick or D-pad looks around; L/R change height; A resets;
X rotates the directional light; Y toggles hardware textures; START exits.
Test 6 starts with the same shader as the white startup triangle and samples
diffuse colors at the vertices on the CPU. Wait for `Vertex colors` before
trying Y. Each mode logs the first triangle, batch, 16 batches and full scene.
The bottom screen shows averaged
FPS and the latest Citro3D timings and draw counts. Compare the same camera
on hardware; emulator timings are not hardware performance measurements.

### Test 6 hardware baseline

New 3DS, `RiverwoodSleepingGiantInn`, 400x240, free camera. The tester
reported approximately 80 FPS with vertex colors and 40-60 FPS after
pressing Y for hardware textures. The camera worked and no visual defects
were noticed. These are informal readings, not a timed route; CPU/GPU
times were not recorded. The counter measures submitted frames, not display
refreshes: this build uses nonblocking frame acquisition without VBlank pacing.
Keep the startup shader and manual Y transition as a known working path.

The converter simplifies larger shapes, groups opaque geometry by material,
packs diffuse maps into 8x8 tiled RGBA4 and bakes approximate point lighting
without occlusion. The renderer adds directional light, modulates textures in
TEV, tests alpha, and sorts blended batches back to front. Increment CTR_MAGIC
and reconvert after changing the binary layout.
