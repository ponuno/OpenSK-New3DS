# CTR sound (Test 89): OpenDSP + Skyrim audio packs

## Backend

`engine/platform/ctr/device_ctr.c` implements the engine's audio device with
libctru `ndsp` and the embedded OpenDSP firmware from
`third_party/opendsp` (BSD-2-Clause, upstream v1.3.1). OpenDSP provides the
DSP firmware, so a retail New 3DS needs no `dspfirm.cdc` on the SD card.

The engine mixer (`engine/audio`) manages up to 32 voices,
including streamed music/voice ADPCM, ADPCM SFX, spatial panning, interior
reverb and category/menu ducking. `device_ctr.c` copies each 512-frame grain
into one of three linear-memory `ndspWaveBuf`s and feeds ndsp channel 0 as
stereo PCM16 at 48000 Hz (polyphase interpolation); `opendspExit` is called
on shutdown/device error. `osk_audio_init` requests core 2 for the mixer
on New 3DS. The asset streamer (`osk_io`) requests 25% of core 1 via
`APT_SetAppCpuTimeLimit(25)`. Both fall back to the default core on failure.
The separate audio reader (`osk_audio_io`) uses the default core.

CTR uses a 4 MiB audio heap (`engine/app/ctr/audio-mem.patch` applied to
`app.c` by `check_shared.sh`) instead of the 6 MiB default so the 64 MiB
normal heap still has room for the SWF menu buffers; with all packs mounted
the audio heap holds the TOCs (~1.1 MiB), soundscape table (804 KiB),
descriptor bank, streams and a resident cache.

## Source-rate DSP mixing

Run `powershell -ExecutionPolicy Bypass -File engine/app/ctr/compare_dsp96.ps1`
from the repository root with the World95 test data installed. It runs the
same CXI twice in Azahar, first with software mixing (`Cart`, mode `J`),
then with multichannel mixing (`CartDSP`, mode `j`). The logs are
`build/ctr-shared/CartCPU95.log` and `build/ctr-shared/CartDSP95.log`.

NDSP resamples and mixes up to ten voices with the stereo stream on
channel 0. Channels 1–4 run at 22050 Hz, 5–8 at 32000 Hz and 9–10 at
11025 Hz. The rates stay fixed so queued samples never change pitch.
ARM11 decodes IMA ADPCM, ramps gain, pans mono sources and tracks speech
peaks for lip sync. The original software mixer handles overflow, other
rates, pitch shifts, low-pass filtering, stereo folding and voices sending
to an active room effect. It also handles all voices when the linear
allocation fails or the output grain differs from 512 frames.

The additional linear allocation is 57728 bytes: four slots of ten
352-frame stereo buffers plus one shared silence buffer. Three slots can
be queued while the mixer fills the fourth. Silent blocks correct the
fractional source-frame balance. `python3 engine/app/ctr/check_dsp96.py`
exercises this queue in WSL with sanitizers and a simulated consumer.

Compare `CTR96 mixer` deltas from the first gameplay sample to `end`.
They measure elapsed time inside `osk_audio_render`, excluding device writes
and cache flushes. Check `CTR96 DSP music blocks`, both drained counters,
device errors, underruns and frame times. Azahar HLE can exercise queueing.
Check actual DSP load, channel timing, loudness and clipping on hardware:
separately routed voices bypass the software output clamp. Check room
transitions, speech animation, lid sleep and HOME suspend/resume too.

## Solitude benchmark and CSND

`test.ps1 -World95 Walk` (mode `W`) looks 70 degrees right toward the
crowd and uses normal analog input to cross the gate square and return.
`WalkForward` (`w`) keeps the original heading. The stick is rotated to
preserve the intended path; strafe speeds and collisions affect distance.
After 60 warm-up
frames it measures 300 paced intervals, excluding screenshot writes. See
`Walk95.log` or `WalkForward95.log` for distance, visible actor count,
mean skin part count, animation work, FPS,
median, p95, maximum frame time and number of intervals above 40 ms.
Check the four `walk96-*.png` captures for missing geometry and compare
the route and actor load across runs. This route does not test camera turns.

`compare_maestro96.ps1` runs `WalkCPU` (`U`) and `WalkMaestro` (`u`)
sequentially on the same CXI. These test modes bypass `pace_30` and keep
the 1/30 simulation step. Reported FPS measures throughput; game time can
advance faster than audio. Both runs use GPU skinning. Only `u` enables
the experimental second texture and TEV path for RGB palette meshes.
The 33 colour stops are sampled per fragment, with linear interpolation
of quantized, gain-adjusted colours. The CPU path samples per vertex
before interpolation. Compare all four images, especially bright edges.
Palette alpha, point lighting, view falloff and animated gain use the
original path. Each hardware ramp costs 2 KiB, up to eight ramps.

Use `powershell -ExecutionPolicy Bypass -File engine/app/ctr/compare_solitude96.ps1`
for the city benchmark. The two runs select `Solitude` (`S`) and
`SolitudeCSND` (`s`) with `test.ps1 -World95`. Both use SolitudeWorld
0x37EDF at the gate square, Castle Dour and the bards' street. Travel
and the first 60 rendered frames at each location are excluded. The next
120 frames are timed before capturing the image. Compare the positions,
drawn parts and omitted groups alongside the frame rate.

Mode `s` decodes one short mono UI effect from the mounted audio pack to
linear PCM16 before the run. It requests a granted channel through libctru,
plays the effect on frame 10 at each location and checks playback status
at submission, on the next frame and on frame 45. A stop counts only
after an observed start. Azahar [2126.2](https://github.com/azahar-emu/azahar/blob/2126.2/src/core/hle/service/csnd/csnd_snd.cpp)
always reports inactive in UpdateState; the CSND check must fail there.
The sounds occur outside the timed windows.
The benchmark checks service state transitions, not audible output or
CPU savings. Confirm the mix on hardware before routing ordinary UI events
through CSND.

`test.ps1 -World95 CartCSND` (mode `N`) uses libctru's `csndInit` after
engine startup, records `csndChannels` and releases the allocation. The
RSF grants `csnd:SND` in place of the unused `$hostio1` service.
Normal gameplay never opens CSND. A nonzero mask only proves channel
allocation. It says nothing about audible playback alongside OpenDSP.

The [CSND service](https://www.3dbrew.org/wiki/CSND_Services) negotiates
channels with the DSP. Only use bits granted at runtime. Although
[libncsnd](https://github.com/PabloMK7/libncsnd/blob/master/include/ncsnd.h)
supports IMA ADPCM, each 256-byte OpenSK block restarts with a four-byte
predictor/index header. Sending concatenated blocks as a continuous stream
would treat those headers as sample data.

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
