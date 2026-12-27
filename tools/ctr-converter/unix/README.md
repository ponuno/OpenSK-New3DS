# OpenSK · New Nintendo 3DS converter

Extract the archive into a writable folder and open a terminal there. Use your own Skyrim (2011) **Data** directory. Choose a separate output directory on a local disk. Keep the game files and cache off the SD card.

## Linux x86-64

The package contains 44 native tools. On Debian/Ubuntu with Python 3.11 or newer:

```sh
sudo apt install python3 python3-venv python3-tk ffmpeg
./OpenSK
```

If a binary fails to load on your distribution, install `build-essential cmake zlib1g-dev` and run `./OpenSK --build` followed by `./OpenSK`. The rebuild uses the included sources.

## macOS (experimental source package)

The first launch compiles the tools for your Mac. Install the Xcode Command Line Tools (`xcode-select --install`), then, with Homebrew:

```sh
brew install cmake ffmpeg python@3.12 python-tk@3.12
PYTHON="$(brew --prefix python@3.12)/bin/python3.12" ./OpenSK
```

Keep the folder in place after setup. Run `./OpenSK` to reopen the app. No signed `.app` is included. This package has not been tested on macOS.

## Usage

Setup uses the internet once to install NumPy, Pillow, etcpak and texture2ddecoder in a private Python environment. Use Python 3.11–3.14. Tk is optional for command-line use. The first conversion can take a long time. Rerunning with the same output reuses completed stages.

```sh
./OpenSK --probe --data "/path/to/Skyrim/Data"
./OpenSK --data "/path/to/Skyrim/Data" --output "$HOME/Skyrim-export" --profile Balanced --voice Original
./OpenSK --verify --output "$HOME/Skyrim-export"
```

Use `--voice Off` if no supported voice archive is installed. `--help` lists profiles, languages and rebuild options. Copy the resulting **OpenSK** folder to `sd:/3ds/OpenSK`. Keep `OpenSK.sha256`, `conversion.log` and `.opensk95` on the computer. Do not distribute converted assets.

OpenSK is distributed under the MIT license. See LICENSE, licenses/meshoptimizer.md and the license in src/third_party/stb/stb_truetype.h. FFmpeg and Python dependencies are installed separately.
