# CTR Test 92: animations, actors and effects

Test 91 ran the original engine simulation and audio but its PICA200 draw path
only consumed terrain and static opaque/alpha-tested meshes.  Test 92 adds the
missing data packs and the draw paths that were left unimplemented.

## Data packs (built from Skyrim LE)

Run `engine/app/ctr/effects92.sh` in WSL with the Windows host tools already
built (`build/host/tools/oskc`).  It writes `build/ctr92/packs` and keeps its
scratch files in `build/ctr92/work`:

- environment: `sky.osk`, `stars.osk`, `skyfx.osk` (merged table + weather sky
  meshes/textures);
- effects: `emittance.osk`, `snow.osk`, `effpal.osk`, `particles.osk`
  (502 sets / 1404 emitters / 361 materials), `magicfx.osk` (428 meshes + the
  placed-model table);
- animations/player: `player_anims.osk`, `player_moves.osk`, `player_skin.osk`,
  `arrows.osk`, `anims_turn.osk`, `ragdoll.osk`, `fpcam.osk`, `tails.osk`;
- actors: `actors.osk` (39 default meshes), `actors_npc.osk`
  (3126 skinned meshes, 9 static NIFs skipped), `actors_static.osk`
  (172 weapons/props).

The Windows checkout's list files use CRLF; `effects92.sh` strips `\r` into
`build/ctr92/work/lists` before passing them to the converters.

`build/ctr92/maps92.bin` + `maps92.idx` bake the 4423 referenced lightmaps at
the 128 cap (131 MiB, 3486 RGB565 / 937 RGBA4).  The CTR renderer reads models
and effects via these maps, so the big engine-side `*_tex.osk` packs are not
copied to the console: they would only stream textures into the 4 MiB engine
texture budget and linear memory.  `maps58.bin`/`maps58.idx` on the SD card
are replaced by these files of the same name.

## Renderer changes

`engine/app/ctr/dynamic92.h` is included by `land_gpu.h`:

- skinned draw items (`OSK_VF_SKINNED` + `item->bones`) are blended on the
  ARM11 into a double-buffered linear arena (2 x 960 KB, two buffers) and
  submitted with the same surface shader; first-person arms, the player body,
  NPCs, creatures and attachments now draw.  The arena cap is 80 parts /
  16000 vertices per frame, prioritised by projected screen area;
- translucent / effect static meshes (magic FX ribbons, discs, spell art) use
  the same arena (48 parts / 6000 vertices);
- `OSK_PARTICLE_DRAW` instances are emitted as camera-facing billboards into
  a 6000-vertex arena slice (1000 sprites per frame) with palette colours
  reduced to a constant from the baked palette texture, additive or alpha
  blending per material;
- `land_gpu.h` raises the map table to 8192 entries (hash 16384), the texture
  cache to 8 MiB and the per-frame texture-read cap to 10, and skips
  `OSK_DRAW_BODY` effect meshes in the static path so dynamic92 owns them;
- when `actors_npc.osk` is present the fixed `actors31.bin` resident table is
  skipped (`resident_skip`); the engine's real skinned actors are used.

`play.h` now draws the sword at the start of the replay route and captures
`sdmc:/arms92.bgr`; Test 92 captures use the `*92` names.  The end of the route
logs:

```
CTR92 dynamic skin <parts> fx <parts> sprites <count> calls <n> verts <skin>/<fx>/<ptc> missing <n> actors engine
```

`test.ps1` temporarily writes `volume=0` / `volume\default=false` into
Azahar's `qt-config.ini` while the automated run executes and restores the
saved bytes on exit, so emulator stutter cannot be heard on the PC.
