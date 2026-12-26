#!/usr/bin/env bash
# Convert the Skyrim LE sound, music and voice archives into OpenSK audio paks.
# Usage: engine/app/ctr/audio89.sh [Skyrim/Data] [out]
set -euo pipefail
cd "$(dirname "$0")/../../.."
data=${1:-"/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"}
out=${2:-build/audio89}
ffmpeg=${FFMPEG:-build/ffmpeg-linux/ffmpeg-master-latest-linux64-gpl/bin/ffmpeg}
tools=build/host/tools/oskc
mkdir -p "$out"
"$tools/osk-audio" --data "$data" --out "$out" --ffmpeg "$ffmpeg" --jobs 6
"$tools/osk-soundscape" --data "$data" --out "$out" --music "$out/music.osk"
"$tools/osk-combatsnd" --data "$data" --out "$out/combatsnd.osk"
ls -l "$out"
