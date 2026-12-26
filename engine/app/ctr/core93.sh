#!/usr/bin/env bash
# Refresh versioned engine tables without rebuilding the CTR world geometry.
set -euo pipefail
cd "$(dirname "$0")/../../.."
data=${1:-"/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"}
out=${2:-build/ctr93/core}
bin=build/host/tools/oskc
lang=${OSK_LANG:-Russian}
mkdir -p "$out"
"$bin/osk-records" --lang "$lang" --data "$data" --out "$out/records.osk" --no-keep-existing --allow-drop
"$bin/osk-uirec" --lang "$lang" --data "$data" --out "$out/ui_records.osk" --models "$out/items.txt"
"$bin/osk-questai" --lang "$lang" --data "$data" --out "$out/quest_ai.osk"
"$bin/osk-env" --data "$data" --out "$out/env.osk"
"$bin/osk-env" --data "$data" --rooms "$out/roomenv.osk"
"$bin/osk-doors" --data "$data" --out "$out/doors.osk" --textures-needed "$out/doors_textures_needed.txt"
"$bin/osk-physics" --data "$data" --list build/ctr58/combined58.txt --list "$out/items.txt" --out "$out/physics.osk" --threads 5
"$bin/osk-navmesh" --data "$data" --interiors-pak build/ctr45/interiors.osk --world Tamriel:-128:127:-128:127 --out "$out/navmesh.osk"
"$bin/osk-navroute" "$out/navmesh.osk" "$out/navroute.osk"
