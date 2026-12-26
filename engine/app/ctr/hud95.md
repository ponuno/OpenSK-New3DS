# New 3DS gameplay HUD

`hooks93.patch` includes `hud95_app.h` in the generated `app.ctr.c`. The
adapter snapshots `OskHudInput` before its stack-local floats expire. It
consumes the quest and message queues because the CTR build uses the rect
HUD without installing the shared baked movie. `hud95.h` submits one PICA
batch after the scene blit, before the activation prompt and dialogue.

The renderer works without additional data. To use the player's own original
compass frame, enemy meter, nine stealth frames and three marker sprites:

```sh
mkdir -p build/hud95
build/host/tools/oskc/osk-hud bake "$DATA" build/hud95/hud.osk --lang Russian
python3 engine/app/ctr/hud95.py build/hud95/hud.osk build/hud95/hud95.bin
```

`DATA` is Skyrim LE's `Data` directory. Use the actual path to `osk-hud`
and the pack's language. The Python step requires Pillow. Install only
`hud95.bin` (30,404 bytes) in the game's `3ds/OpenSK58` data directory.
The startup log `CTR95 HUD ... art 1` confirms that the sprites loaded;
`art 0` uses the built-in fallback. Do not distribute the extracted assets.

Memory: a 256×128 RGBA4 surface and 144 vertices including UVs (70,720
linear bytes with 28-byte RwVertex). The optional art lives in regular RAM.
If less than 128 KiB of linear memory is available before first allocation,
the renderer defers allocation and retries on a later visible frame.

Verification:

* Full build: `CTR_CHECK_OUT=build/hud95 bash engine/gfx/ctr/check_shared.sh`
  checks the shared code only. Also compile and link the CTR frontend
  (`engine/app/ctr/build.sh` normally uses `build/ctr-shared`).
* Test crouching unseen and near enemies, looking at an ally, at a hostile
  and away again, hitting different targets and killing the last one.
  At Bleak Falls Temple (cell `0x371DE`, `-4040 742 590`, yaw `1.571`),
  the campfire bandits can trigger MS13 and the enemy bar before a hit.
* Take an item, turn away from a tracked quest, enter dialogue and reload.
  Check normal/wide mode, HUD scale, zero opacity, crosshair off, FPS on,
  low health and the lower-screen radar. Check the center cross and the
  action prompt separately: toggling the crosshair hides both without
  hiding the compass.
