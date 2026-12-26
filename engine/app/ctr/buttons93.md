# New 3DS prompts in Scaleform movies

Keep `buttons93.h`, `buttons93-ui.h`, `buttons93-draw.inc` and the three
`buttons93-*.c.patch` files together in `engine/app/ctr`. The patch loop in
`engine/gfx/ctr/check_shared.sh` runs before the existing controller probes.
It normalizes CRLF and patches the output copies of `swf_clip.c`, `ui_swf.c`
and `ui_swf_menus.c`. Use a full `bash engine/app/ctr/build.sh` for the
first integrated build; `relink` reuses the old SWF objects. No converter,
movie repack, manual include in `main.c` or new asset is required.

Isolated ARM11 check from the repository root in WSL:

```sh
CTR_CHECK_OUT=build/buttons93 bash engine/gfx/ctr/check_shared.sh
```

`swf_pak.inc` exports named sprites, sometimes several per name, with
separate cap and symbol children. The player tags each matching placement
and draws one atlas cell instead of descending into those children. Bounds
and ActionScript still see the original children. Image -3 is reserved for
the atlas; -2 remains the local map. If upload fails, the original sprite
still renders. The 128x128 atlas costs one RGBA4 page (32 KiB) per UI
session and is freed by `osk_ui_swf_shutdown`.

Check with a trade or craft menu (A, Y, X), a conversation (B), a book
(L/R), a lock (Circle Pad, C-stick, B), and wait (A/B). The minimum cap
height is 34/544 of the screen, about 15 pixels before the menu-specific
zoom. `PS3_X` is square → Y, `PS3_Y` triangle → X. Journal tab triggers
are L/R, inventory charge is SELECT. The map's START shortcut and clickable
stick prompts are suppressed because the CTR menu input cannot send them.

`poly84` still discards the original inventory/magic and map footers and
crops the journal. If integrating a different layout, keep the button and
its caption under the same transform and crop; bypassing the crop for
image -3 alone would leave floating buttons. The lower-screen native
labels and non-SWF HUD sprites use different renderers.
