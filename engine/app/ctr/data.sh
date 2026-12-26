#!/usr/bin/env bash
# Generate only the upstream paks exercised by the ARM11 logic test.
set -euo pipefail
cd "$(dirname "$0")/../../.."
data=${1:-"/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"}
out=build/ctr-shared
bin=build/host/tools/oskc
mkdir -p "$out"
"$bin/osk-world" --data "$data" --world Tamriel --min-x 3 --max-x 7 --min-y -14 --max-y -9 \
    --no-lod --no-tree-lod --no-grass --out "$out/world_tamriel.osk"
"$bin/osk-world" --data "$data" --lang "${OSK_LANG:-Russian}" --interiors --cell-ids 0x133C6,0x133C9 --out "$out/interiors.osk"
cat "$out/meshes_needed.txt" "$out/interiors_meshes_needed.txt" | sort -u > "$out/combined42.txt"
"$bin/osk-physics" --data "$data" --list "$out/combined42.txt" --out "$out/physics.osk" --threads 5
"$bin/osk-collision" --data "$data" --list "$out/combined42.txt" --out "$out/collision42.osk" \
    --report "$out/collision_report" --threads 5
"$bin/osk-records" --data "$data" --lang "${OSK_LANG:-Russian}" --out "$out/records.osk"
"$bin/osk-uirec" --data "$data" --lang "${OSK_LANG:-Russian}" --out "$out/ui_records.osk"
"$bin/osk-script" convert --data "$data" --out "$out/scripts.osk"
"$bin/osk-env" --data "$data" --out "$out/env.osk"
"$bin/osk-env" --data "$data" --rooms "$out/roomenv.osk"
"$bin/osk-questai" --lang "${OSK_LANG:-Russian}" --data "$data" --out "$out/quest_ai.osk"
"$bin/osk-navmesh" --data "$data" --world Tamriel:3:7:-14:-9 --out "$out/navmesh.osk"
"$bin/osk-navroute" "$out/navmesh.osk" "$out/navroute.osk"
"$bin/osk-anim" convert "$data/Skyrim - Animations.bsa" "$out/anims.osk" "$out/anims_report.md" \
    --meshes "$data/Skyrim - Meshes.bsa"
