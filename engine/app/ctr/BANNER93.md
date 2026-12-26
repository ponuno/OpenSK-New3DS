# OpenSK93 CIA banner and Home Menu sound

Assets are generated locally from Skyrim LE; no game data or generated banner is tracked.

## Generate

```sh
python engine/app/ctr/banner93.py \
  --data "C:/Program Files (x86)/Steam/steamapps/common/Skyrim/Data" \
  --out build/banner93
```

Outputs in `build/banner93/`:

- `banner.bnr` — 3DS CBMD banner (CGFX image + BCWAV sound), passed to makerom.
- `banner_preview.png` / `banner_4444.png` — previews.
- `dragon_source.png` — render of `meshes/interface/logo/logo.nif` with original DDS textures.
- `ui_levelup_banner_clip.wav` and `banner_sound.cwav` — original `sound/fx/ui/ui_levelup.wav` clip.

The dragon is flipped horizontally when composed so its head faces the same way as the
original Skyrim title emblem. The level-up sound is a 2.95 s window (1.90–4.85 s) because
the Home Menu CBMD BCWAV limit is 3 s; 44.1 kHz stereo PCM16 is kept without resampling.

## Build

`engine/app/ctr/build.sh` automatically adds `-banner ../banner93/banner.bnr` to the
makerom invocation when `build/banner93/banner.bnr` exists. No `ctr.rsf` change is needed.

Verified locally: `makerom` accepted the banner and `ctrtool` reported ExeFS section
`banner` matching the input bytes. Hardware Home Menu appearance/sound still needs a
real New 3DS check.
