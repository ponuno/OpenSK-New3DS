#!/usr/bin/env bash
# Test 45 fixture: build/ctr45. The build/ctr-shared paks reused untouched (copied, never modified),
# plus a regenerated interiors.osk that adds Bleak Falls Barrow's first dungeon cell to the two
# Riverwood interiors of Tests 42-44, and the collision / physics / navmesh / navroute built from
# the combined mesh list (ctr-shared's exterior meshes_needed.txt + the new interiors' list).
#
# Cells (form id, editor id, name):
#   0x000133C6 RiverwoodSleepingGiantInn  "Sleeping Giant Inn"   (existing)
#   0x000133C9 RiverwoodRiverwoodTrader   "Riverwood Trader"     (existing)
#   0x000371DE BleakFallsBarrow01         "Bleak Falls Temple"    (new: the first dungeon cell)
#
# Usage: bash engine/app/ctr/dungeon.sh [Skyrim Data dir]
set -euo pipefail
cd "$(dirname "$0")/../../.."
if [[ $# -ge 1 ]]; then data=$1
elif [[ -d "/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data" ]]; then
    data="/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"
else
    data="/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"
fi
shared=build/ctr-shared
out=build/ctr45
bin=build/host/tools/oskc
mkdir -p "$out"
"$bin/osk-doors" --data "$data" --out "$out/doors.osk"

# The three interior cells: the two Riverwood interiors plus the barrow's first cell.
# Writes next to --out: interiors_meshes_needed.txt, interiors_report.txt, interiors_refs.csv.
"$bin/osk-world" --data "$data" --lang "${OSK_LANG:-Russian}" --interiors \
    --cell-ids 0x133C6,0x133C9,0x371DE --out "$out/interiors.osk"

# Combined mesh list: the original exterior list (reused untouched) + the new interiors' meshes.
cat "$shared/meshes_needed.txt" "$out/interiors_meshes_needed.txt" | sort -u > "$out/combined45.txt"

"$bin/osk-physics" --data "$data" --list "$out/combined45.txt" --out "$out/physics.osk" --threads 5
"$bin/osk-collision" --data "$data" --list "$out/combined45.txt" --out "$out/collision45.osk" \
    --report "$out/collision45_report" --threads 5

# Navmesh: the same exterior window as data.sh plus exactly the interior cells of the new pak
# (read from its cell:interior:<EDID> entry names; --no-door-interiors keeps the fixture to these
# three cells instead of pulling in door-linked neighbours such as the sanctum 0x371DD).
"$bin/osk-navmesh" --data "$data" --world Tamriel:3:7:-14:-9 \
    --interiors-pak "$out/interiors.osk" --no-door-interiors --out "$out/navmesh.osk"
"$bin/osk-navroute" "$out/navmesh.osk" "$out/navroute.osk"

# The paks Test 45 reuses untouched from build/ctr-shared (read-only source, copied as they are).
for pak in world_tamriel.osk records.osk ui_records.osk scripts.osk env.osk roomenv.osk \
           quest_ai.osk anims.osk actor_records.osk; do
    cp "$shared/$pak" "$out/$pak"
done

echo "ctr45 fixture ready in $out: interiors.osk (3 cells), collision45.osk (deploy as collision.osk)," \
     "physics.osk, navmesh.osk, navroute.osk + 9 paks reused from $shared"
