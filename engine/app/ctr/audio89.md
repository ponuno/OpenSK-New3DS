# CTR sound (Test 89): OpenDSP + Skyrim audio packs

## Backend

`engine/platform/ctr/device_ctr.c` implements the engine's audio device with
libctru `ndsp` and the embedded OpenDSP firmware from
`third_party/opendsp` (BSD-2-Clause, upstream v1.3.1). OpenDSP provides the
DSP firmware, so a retail New 3DS needs no `dspfirm.cdc` on the SD card.

The engine mixer (`engine/audio`) renders 32 voices at 48 kHz stereo s16,
including streamed music/voice ADPCM, ADPCM SFX, spatial panning, interior
reverb and category/menu ducking. `device_ctr.c` copies each 512-frame grain
into one of three linear-memory `ndspWaveBuf`s and feeds ndsp channel 0 as
stereo PCM16 at 48000 Hz (polyphase interpolation); `opendspExit` is called
on shutdown/device error. The mixer/IO threads are created by `osk_audio_init`
and the I/O thread asks libctru for core 1 (`APT_SetAppCpuTimeLimit(25)`).

CTR uses a 4 MiB audio heap (`engine/app/ctr/audio-mem.patch` applied to
`app.c` by `check_shared.sh`) instead of the 6 MiB default so the 64 MiB
normal heap still has room for the SWF menu buffers; with all packs mounted
the audio heap holds the TOCs (~1.1 MiB), soundscape table (804 KiB),
descriptor bank, streams and a resident cache.

## Converting the data

From WSL with `build/host/tools/oskc` built and a Linux ffmpeg in
`build/ffmpeg-linux/.../bin/ffmpeg` (or `FFMPEG=/path`):

```sh
wsl bash engine/app/ctr/audio89.sh    # sounds.osk, music.osk, voices.osk, soundscape.osk, combatsnd.osk
wsl bash engine/app/ctr/audio_voices.sh  # optional/full: voices_quests.osk, voices_generic.osk
```

The base conversion is ~3.5 min and yields about 714 MiB; the full voice
slice additionally took 1402 s here and produced `voices_quests.osk`
(1,371,824,746 bytes) + `voices_generic.osk` (1,252,435,412 bytes), taking
about 3.13 GiB (3.36 GB) with the base packs. `audio_voices.sh` needs
`records.osk` and `actor_records.osk` from the same install (the 3rd argument,
defaults to the output directory).

Copy the packs next to `ui_records.osk` and the SWFs in `3ds/OpenSK58`
(`sounds.osk music.osk voices.osk voices_quests.osk voices_generic.osk
soundscape.osk combatsnd.osk`). `app.c` mounts the five main packs (5/5 in
the `app: audio ok` line); `soundscape.osk` is the 6th and `combatsnd.osk`
is mounted by the asset paks for `strike_sounds.c`.

## CIA exheader (DSP RAM)

`engine/app/ctr/ctr.rsf` is the application exheader. OpenDSP reads its
mailbox at `0x1FF41A00` (DSP RAM, `0x1FF00000-0x1FF7FFFF`), so the exheader
must grant that whole range. `makerom -desc app:7` overwrites the RSF kernel
capabilities with its preset (only the two small default windows
`0x1FF50000-0x1FF57FFF` and `0x1FF70000-0x1FF77FFF`), which caused the Test 89
data abort in `find_mailbox`. `build.sh` therefore builds with `ctr.rsf`
without `-desc`; `ctrtool -i` must show `IoMapping: 0x1FF00000-0x1FF7FFFF`.
The RSF keeps OpenSK's 178MB New3DS mode, 804MHz/L2, filesystem access,
31 dependencies and service list (plus `APT:U`), and adds the DSP RAM mapping.

## File handles (Test 91)

The 3DS FS service allows only a small number of open files per process
(HARDWARE Test 90: the 18th open failed with `0xD860466C`, FS out of
resources, so `records.osk` and `maps58.bin` could not be opened after the
audio packs were mounted). `engine/platform/ctr/files.c` now multiplexes
`OskFile` slots onto at most 12 real FS handles with an LRU cache, like the
Vita backend; `OskFile.fd` is a 1-based slot index, not an OS handle.

## Evidence in the log (Azahar HLE and hardware)

- `CTR audio OpenDSP fw ... caps ...` — ndsp channel configured through OpenDSP.
- `app: audio ok, 5/5 packs` and `soundscape: 50 music types, 258 tracks, ...`.
- Every 150 frames plus walk/end: `CTR89 audio ...` with active voices,
  streams, underruns, dropped/rejected commands, load/device errors, cache,
  heap use, music type/track and footstep count.
- `soundscape: music ...`, `dialogue: voice start ... -> queued` and
  `dialogue: voice playing after ... ms` show music and spoken lines.
- `CTR audio close writes N dropped 0`; on OpenDSP hardware it is followed by
  `CTR audio DSP frames ... late ... fifo_empty ... load ... peak ...`.

Automated check: `powershell -ExecutionPolicy Bypass -File engine/app/ctr/test.ps1 -Play`
(runs `check89.py`). `build/deploy89.py` verifies Azahar and the physical SD,
copies with exclusive create + fsync, re-reads and streams SHA-256 into
`build/ctr-shared/OpenSK89.sha256`.
