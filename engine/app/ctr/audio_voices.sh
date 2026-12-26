#!/usr/bin/env bash
# Convert every voice line somebody in the game can speak: voices_quests.osk + voices_generic.osk.
# Needs records.osk and actor_records.osk from the same game install and the base voices.osk.
# Usage: engine/app/ctr/audio_voices.sh [Skyrim/Data] [out] [records-dir]
set -euo pipefail
cd "$(dirname "$0")/../../.."
data=${1:-"/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"}
out=${2:-build/audio89}
records=${3:-"$out"}
ffmpeg=${FFMPEG:-build/ffmpeg-linux/ffmpeg-master-latest-linux64-gpl/bin/ffmpeg}
tools=build/host/tools/oskc
mkdir -p "$out"
"$tools/osk-audio" --data "$data" --out "$out" --slice-voices --records "$records/records.osk" \
    --actor-records "$records/actor_records.osk" --exclude-pak "$out/voices.osk" \
    --quest-pak voices_quests.osk --ffmpeg "$ffmpeg" --jobs 6
ls -l "$out"
