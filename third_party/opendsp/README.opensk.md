# OpenDSP in OpenSK (CTR)

Vendored from https://github.com/Cellenseres/OpenDSP at commit
`7302b7a75719ccf7ef915547a0d2a41a9becc17b` (v1.3.1, BSD-2-Clause).
The firmware image and codec banks in `firmware/banked` are upstream build
products; `library/` and `third_party/` are compiled by
`engine/app/ctr/build.sh` with devkitARM.

OpenSK uses OpenDSP as the Nintendo 3DS DSP firmware for libctru `ndsp`:
`engine/platform/ctr/device_ctr.c` plays the engine's 48 kHz stereo PCM mix
through one ndsp channel (OpenDSP's embedded firmware, no `dspfirm.cdc` on
the SD card). The rest of `library/` (WAV/AAC/MP3/Ogg streaming) is linked
only if referenced; the linker's `--gc-sections` drops unused decoders.

See `LICENSE` for the upstream license and `docs/GUIDE.md` for the upstream
integration guide.
