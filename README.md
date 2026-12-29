# OpenSK: Skyrim

[Русский](release/ctr/README.ru.md) · **English**

**Play The Elder Scrolls V: Skyrim on a New Nintendo 3DS.** The top screen shows the world; the touchscreen handles your map, inventory, magic, quests, and settings.

[Installation](#installation) · [Controls](#controls) · [Updating](#updating) · [Troubleshooting](#troubleshooting) · [Support](#support)

OpenSK is an independent, open-source engine for The Elder Scrolls V: Skyrim (2011). This port is based on [OpenSK-Vita v1.3.0](https://github.com/j-w-i/OpenSK-Vita/releases/tag/v1.3.0) and uses game data from your own copy of the game.

> [!IMPORTANT]
> **Game files are not included.** You need your own legally obtained copy of Skyrim for Windows. A PC converter prepares the data for your SD card. Once setup is complete, you can play without a PC.


> [!WARNING]
> **Gameplay bugs:** Gameplay logic comes from the shared OpenSK-Vita engine and is not changed by this port. If a gameplay/engine bug also occurs on Vita, please report it to the original project instead. Report only performance, UI, saving, graphics and gameplay issues confirmed to exist only in the New 3DS version. Include steps to reproduce, and for performance issues also name the scene and measured FPS.

## What you need

| | Requirements |
| --- | --- |
| **Console** | New Nintendo 3DS, New Nintendo 3DS XL, or New Nintendo 2DS XL. Original 3DS and 2DS models are not supported: the game needs the 178 MB memory mode and the faster processor. |
| **Homebrew** | Luma3DS custom firmware and a CIA installer such as FBI. |
| **Storage** | A FAT32 SD card and several gigabytes of free space on both the PC and the card. Check the finished output folder for the exact size. |
| **Game data** | The Elder Scrolls V: Skyrim (2011) for Windows with `Skyrim.esm` and `Update.esm`. Special Edition is not supported. |
| **Converter** | Windows 10/11 x64, Linux x64 (glibc 2.28+) or macOS 12+ on Apple Silicon (experimental). |
| **Audio** | FFmpeg is bundled with the converters. Voice dialogue requires an installed voice archive and a selected voice language. |

## Installation

### 1. Download the CIA and converter

Extract the release archive. It contains two main files:

| File | Purpose |
| --- | --- |
| `OpenSK-Skyrim-New3DS.cia` | The game for New 3DS. Copy it to the SD card and install it with FBI. |
| `OpenSK-3DS-Windows-x64.zip` | The Windows converter. Extract the whole folder and run `OpenSK.exe`. |
| `OpenSK-3DS-Linux-x64.AppImage` | Allow execution in file properties, then double-click. |
| `OpenSK-3DS-macOS-arm64.zip` | Extract and open **OpenSK Converter.app**. Apple Silicon only, untested and not notarized. |

Use a CIA and converter from the same release. Older or mismatched data packs may fail to load.

### 2. Convert your Skyrim data

**Linux and macOS:** [Open the converter](release/ctr/README.md#installation), choose Skyrim's `Data` directory, a separate output directory, profile and languages. Click **Convert**, then **Verify**. Continue with step 3.

**Windows**

Use simple paths with Latin characters for the game, converter, and output folder. For example:

| Field | Example |
| --- | --- |
| Converter | `C:\OpenSK\OpenSK.exe` |
| Skyrim Data folder | `D:\Skyrim\Data` |
| Output folder | `D:\OpenSK_out` |

1. Run **`OpenSK.exe`**. All required tools are included in the converter folder.
2. Select the **`Data` folder** of your Skyrim (2011) installation, or the installation root. The original archives are never modified.
3. Choose a **quality profile**: `Performance`, `Balanced`, or `Quality`.
4. Choose the text language. Optionally enable voice dialogue and select a voice language.
5. Select a separate **output folder** and start the conversion. Conversion can take a while; keep the window open and check that enough disk space is free.
6. Wait for completion. The output folder will contain **`OpenSK`** and **`OpenSK.sha256`**.

All three profiles build `maps110.bin` automatically. The converter keeps textures used by the CPU and those that lose too much detail in their original format. Copy `maps58.bin` and `maps58.idx` too. To compare with uncompressed textures, close the game and move `maps110.bin` off the card.

> [!TIP]
> The text language is selected in the converter. Menu and HUD language can be changed in the game settings. If your Skyrim copy does not contain the selected language, the converter reports it in `conversion.log`.

> [!WARNING]
> Copy the complete `OpenSK` folder from one conversion. Keep `OpenSK.sha256` next to it on your PC for verification. Do not copy the Skyrim `Data` folder to the card.

### 3. Copy the output to the SD card

Create `3ds/OpenSK/` at the root of the SD card and copy the **contents** of the converted `OpenSK` folder into it. An extra nested folder will prevent the game from finding the data.

```text
SD card/
└── 3ds/
    └── OpenSK/
        ├── maps110.bin
        ├── language93.txt
        ├── worlds.osk
        ├── world_tamriel.osk
        ├── maps58.idx
        ├── maps58.bin
        ├── sounds.osk
        ├── music.osk
        ├── ...
        └── saves/               (created by the game)
```

Install `OpenSK-Skyrim-New3DS.cia` from the SD card with FBI. The CIA is only needed for installation and may be removed afterwards. Before replacing data during an update, back up `3ds/OpenSK`, especially `saves/`.

### 4. Launch and play

1. Launch **OpenSK: Skyrim** from the HOME Menu.
2. Wait for the title screen and choose **New Game** or **Continue**.
3. For a first run, complete the introduction and save through the journal (`ZL`) or with a quicksave (`L + START`).

## Controls

The **top screen** shows the game world. The **lower touchscreen** is used for the map, inventory, magic, journal, dialogue, and settings.

| Input | Action |
| --- | --- |
| Circle Pad | Move |
| C-Stick | Camera and look |
| **A** | Interact and confirm |
| **B** | Sprint and back in menus |
| **X** | Jump |
| **Y** | Draw or put away weapon |
| **L / R** | Left / right hand |
| **ZL** | Journal: quests, save, load, settings |
| **ZR** | Shout |
| D-pad up / down | Favorites / sneak |
| D-pad left / right | Camera view and distance |
| **SELECT** | Wait |
| **START** | Pause and exit the game |
| **L + START** | Quick save |
| **R + START** | Quick load |

<details>
<summary><strong>Touchscreen and settings</strong></summary>

- **Map:** local map and objective and door markers.
- **Inventory:** items, equipment, books, and letters; switch weapons and magic.
- **Magic and skills:** select spells, level up, and choose perks.
- **Journal:** active quests, save and load slots, audio, subtitle, and control settings.
- **Wide Mode:** upscales the top screen to 800×240. Toggle it in the display settings.
- **Subtitles:** speaker names and general subtitles can be disabled in settings.

</details>

## Updating

1. Back up `3ds/OpenSK/`, especially `saves/` and any `settings_intro95.cfg` / `.oss` files.
2. Install the new CIA with FBI. Existing data and saves remain in place.
3. When upgrading from the first release to the v1.3.0 base, **reconvert your game data** with the matching converter. Copy the full output, including `wardrobe.osk`. Keep your `saves/` directory and `settings93.cfg`.
4. The CTR save image buffer is **1 MiB**. Do not power off the console while a save is being written.

> [!WARNING]
> Never replace only part of `OpenSK`. If `OpenSK.sha256` changed, use the complete set from one conversion.



## Support

If you enjoy OpenSK for new 3DS, you can support development on Boosty. Thank you!

[![Support ponuno on Boosty](https://img.shields.io/badge/Support_ponuno-Boosty-F15F2C?style=for-the-badge)](https://boosty.to/ponuno/donate)


## Troubleshooting

| Problem | What to check |
| --- | --- |
| Black screen after launching the CIA | Make sure you use a New Nintendo 3DS/2DS with Luma3DS. Verify that the correct CIA is installed and that 178 MB mode is enabled. |
| Data fails to load | Check that the contents of `OpenSK` are directly inside `sdmc:/3ds/OpenSK/`, not in a nested folder. Verify the files against `OpenSK.sha256`. |
| No sound or speech | Check volume and audio settings. Voice dialogue requires a voice archive in the source Skyrim copy and a selected voice language during conversion. |
| Converter stops or reports errors | Check free disk space, Latin paths, and the presence of `Skyrim.esm` + `Update.esm`. Open `conversion.log` in the output folder for the failed step. |
| Low FPS in a city or on the cart | Try the `Performance` profile. Performance depends on the scene |
| A save will not load | Do not mix data from different versions. Restore `saves/` from a backup and check free space on the SD card. |
| 3DS Recorder stops when OpenSK starts | In Luma3DS, enable **Enable loading external FIRMs and modules** and **Enable game patching**. In Recorder, enable [Launch On Startup](https://github.com/BolgarMaxym97/3ds-recorder/blob/main/docs/guide.md#launch-on-startup), restart the console, then press **R + SELECT** inside OpenSK. Tested on New 3DS XL with Recorder 2.3.0. |

## Developer reference

<details>
<summary><strong>Build the CIA and run checks</strong></summary>

From the repository root, with devkitPro/libctru/Citro3D/OpenDSP installed:

```sh
source ~/devkitpro-env.sh
CTR_CHECK_OUT=build/ctr-shared bash engine/app/ctr/build.sh
```

The build uses `engine/app/ctr/build.sh` and local `makerom`/`ctrtool` binaries. Host checks:

```sh
cmake --preset host
cmake --build --preset host -j4
ctest --test-dir build/host -L fast --timeout 900 --output-on-failure
```

`engine/app/ctr/test.ps1` runs isolated Azahar scenarios: `-ExitOnly`, `-ContinueProbe`, `-World95 Helgen`, `-World95 CartDSP`, `-World95 Solitude`.

</details>

<details>
<summary><strong>Prepare release files</strong></summary>

Stage public files without game data:

```powershell
powershell -ExecutionPolicy Bypass -File release\ctr\package_release.ps1 `
  -Cia build\ctr-opensk\OpenSK-Skyrim-New3DS.cia `
  -ConverterZip build\OpenSK-3DS-Windows-x64.zip
```

The script copies the CIA, converter ZIP, readmes, licence, and credits, then writes and verifies `SHA256SUMS.txt` and `manifest.json`.

</details>

### Source and tests

| Directory | Contents |
| --- | --- |
| [engine/app/ctr](engine/app/ctr) | PICA200 renderer, audio, intro, test scenarios, and CIA packaging |
| [engine](engine) | Shared engine: world, actors, quests, UI, and saves |
| [tools/ctr-converter](tools/ctr-converter) | Windows converter and graphical frontend |
| [tools/oskc](tools/oskc) | Game data conversion tools |
| [scripts](scripts) | Build and server scripts |
| [docs](docs) | Technical notes and decision logs |
| [release/ctr](release/ctr) | Release readmes and packaging script |

Many tests run on a PC with synthetic data. Real-archive scenarios require environment variables and a prepared data set.

## Credits

- **[OpenSK-Vita](https://github.com/j-w-i/OpenSK-Vita)** — shared engine and converter.
- **saliam** — “Skyrim logo” model for the 3D HOME Menu banner (CC BY 4.0).
- **devkitPro, libctru, Citro3D, and [OpenDSP](https://github.com/Cellenseres/OpenDSP)** — 3DS development tools, graphics, and audio.
- **meshoptimizer and FFmpeg** — geometry processing and media handling.

See [CREDITS.md](release/ctr/CREDITS.md) and the licence files inside the converter ZIP for full attributions.

## License

OpenSK is distributed under the **MIT License**. See [LICENSE](LICENSE). Third-party components retain their respective licences.

This unofficial fan project is not affiliated with or endorsed by Bethesda Softworks or ZeniMax Media. The Elder Scrolls V: Skyrim and related trademarks belong to their respective owners. **Do not redistribute converted game packs:** they contain assets from the original game.

