# Render validation on Azahar — prior art and Test 47 recommendation

Read-only survey for the testing agent. No emulator runs, builds or SD writes performed.

## How prior 3DS projects capture screenshots on Azahar

No Azahar screenshot API or hotkey is used anywhere. The app dumps its own
framebuffer to Azahar's virtual SD (`%APPDATA%\Azahar\sdmc`), and PowerShell
collects the files.

1. **In-app GPU readback** — `capture()` in `engine/gfx/ctr/river.c:2936`
   (under `#ifdef RW_CAPTURE`, viewer only):
   - `gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL)` gets the top-left
     framebuffer pointer.
   - `GSPGPU_InvalidateDataCache(pixels, 400*240*3)` makes the GPU-written
     pixels visible to the ARM11 (the actual readback step).
   - Writes raw BGR to `sdmc:/<name>.bgr`, un-rotating the 90°-rotated top
     framebuffer in software: `pixels[(x*240+y)*3]`, rows y = 239..0.
   - Format: 400x240, 3 bytes/px BGR, exactly 288,000 bytes.
   - Triggered at fixed frame numbers in the scripted capture run
     (`river.c:3278+`); log goes to `sdmc:/Riverwood-capture.txt`.

2. **PowerShell harness** — `build/river/capture24.ps1`, `border23.ps1`,
   `engine/app/ctr/test.ps1`:
   - `Start-Process 'C:\Program Files\Azahar\azahar.exe' <file.cxi> -PassThru`.
   - Poll `$env:APPDATA\Azahar\sdmc` until the expected final `.bgr`/log
     appears with `LastWriteTime -ge $start` (timeout 55–300 s).
   - Copy fresh `.bgr` + log into `build/river/capture<N>/`;
     `finally { $p.CloseMainWindow() }`.

3. **Host-side decode/compare** (Python + Pillow):
   - `Image.frombytes('RGB', (400,240), raw, 'raw', 'BGR')`
     (`build/river/convert_capture.py`, `compare24.py`).
   - Pixel diff vs a saved baseline with `ImageChops.difference`, counting
     changed pixels and RGB delta extrema (`build/river/check_cache22.py`);
     animation makes frames non-bit-identical, so thresholds, not equality.
   - Log assertions by regex: no `failed|timeout`, exact region-switch
     sequences, `.bgr` size == 288000 (`build/river/check28.py`).

4. **Host-side terrain data validation without any emulator** (the closest
   prior art to automated terrain geometry checks):
   - `python tools/oskc/skyline.py <worldA> <worldB> --terrain` builds a
     469x369 height field from region LAND grids (17x17x7 float grids, z
     sampled `[::8,::8]`) and compares world builds.
   - `build/river/check_regions.py` asserts registry/region header
     invariants (magic, page ranges, cell coverage, door tables).
   - `build/river/floor_probe.py` samples the walk-grid height at named
     world coordinates and prints neighbours.

## Recommendation: automated terrain geometry validation for Test 47

The native engine app (`engine/app/ctr`) is **headless** (Test 46 README:
undrawn mode, CPU payloads only, no PICA objects, graphics paks absent).
There is no framebuffer, so GPU readback is impossible there — validation
must be numeric, logged, and checked by the existing harness pattern.

1. **In-app CPU-side checks** (new `CTR47 check` lines, same style as
   batch.h / Test 46):
   - Sample the loaded terrain/collision height grid at fixed world
     coordinates (mirror `floor_probe.py`) and assert exact expected heights
     within a small tolerance; log `load check:`-style comparisons.
   - Assert terrain payload invariants per region/page: vertex and index
     counts, index ranges, bounding boxes, detail-page byte ranges — the
     in-app mirror of `check_regions.py`.
   - Cross-check against golden values produced on the host from the same
     paks (e.g. `skyline.py --terrain` output), embedded in the test, so a
     stale or misconverted pak fails loudly.
2. **Harness**: copy `test.ps1` — launch Azahar with the Test 47 CXI, poll
   `%APPDATA%\Azahar\sdmc\OpenSK47.txt` for `CTR47 PASS`, then run a
   `check-log.ps1`-style validator that asserts each expected
   `CTR47 check NAME OK` line exactly once, no FAIL, no DIFFERS.
3. **If a rendered frame is ever required**, the only proven readback path
   is the viewer's `capture()` (`river.c:2936`): framebuffer pointer +
   `GSPGPU_InvalidateDataCache` + software un-rotation to a `.bgr` on sdmc,
   collected by a `capture24.ps1`-style poller and diffed with Pillow
   against a baseline with a changed-pixel threshold. That belongs to
   `engine/gfx/ctr` with `RW_CAPTURE=1`, not to the headless engine app.

## Limits

- Azahar timings are emulator readings, not hardware proof (project rule:
  speed and pictures count only from a real device).
- Moving elements (water, NPCs, elapsed-time animation) make pixel diffs
  non-deterministic; compare fixed cameras only and use thresholds.
