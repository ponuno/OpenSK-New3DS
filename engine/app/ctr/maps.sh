#!/usr/bin/env bash
# Generate build/ctr51/maps51.bin: every texture in build/ctr51/list51.txt -- the CTR 51-cell
# model list (build/ctr51/textures_referenced.txt) combined with the shared
# build/ctr-shared/textures_needed.txt, sorted unique, normal maps excluded -- converted by osk-ctr's own
# convert() from tools/oskc/main_ctr.cpp at the 128 cap in visual mode (true RGB565 when the
# source mip has no alpha, RGBA4 otherwise), PICA200 8x8 tiled, from Skyrim LE.
#
# Format (little-endian, no padding): u32 count, then per texture
#   u64 osk_path_key, u32 width, u32 height, u32 isRGB565 (1 or 0), width*height*2 tiled bytes.
#
# Usage: bash engine/app/ctr/maps.sh [Skyrim LE Data dir]
set -euo pipefail
cd "$(dirname "$0")/../../.."

# Git Bash has no host compiler (and cannot run the WSL-built tools): re-exec under WSL.
# MSYS_NO_PATHCONV keeps Git Bash from rewriting the /mnt/c path into a Windows one.
if ! command -v g++ >/dev/null 2>&1; then
    if command -v wsl.exe >/dev/null 2>&1; then
        root=$(pwd -W | sed -e 's|^\([A-Za-z]\):|/mnt/\L\1|' -e 's|\\|/|g')
        exec env MSYS_NO_PATHCONV=1 wsl.exe -e bash -lc 'cd "$1" && shift && exec bash engine/app/ctr/maps.sh "$@"' _ "$root" "$@"
    fi
    echo "maps.sh: no host C++ compiler; run under WSL/Linux or install g++" >&2
    exit 1
fi

data=${1:-}
if [[ -z $data ]]; then
    for d in "/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data" \
             "/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"; do
        [[ -d $d ]] && data=$d && break
    done
fi
[[ -n $data ]] || { echo "maps.sh: Skyrim LE Data dir not found; pass it as \$1" >&2; exit 1; }

out=build/ctr51
list=$out/textures_referenced.txt
[[ -f $list ]] || { echo "maps.sh: $list missing (run engine/app/ctr/models.sh first)" >&2; exit 1; }
shared=build/ctr-shared/textures_needed.txt
[[ -f $shared ]] || { echo "maps.sh: $shared missing" >&2; exit 1; }
mkdir -p "$out"

# 51-cell list: the 51-cell model textures plus the shared landscape/water textures.
list51=$out/list51.txt
sort -u "$list" "$shared" > "$list51"

# Shared conversion code: the prefix of tools/oskc/main_ctr.cpp down to convert() (the line
# after it is "static bool portraits=false;"). The prefix must sit exactly at build/ctr51 so
# its relative includes („../../engine/...“) still resolve to the repo root.
prefix=$out/.maps_ctr_prefix.inc
awk '/^static bool portraits=false;/{exit} {print}' tools/oskc/main_ctr.cpp > "$prefix"
grep -q "static Texture convert" "$prefix" || {
    echo "maps.sh: failed to extract the convert() prefix from tools/oskc/main_ctr.cpp" >&2
    exit 1
}
[[ -f $out/../../engine/gfx/ctr/scene.h ]] || {
    echo "maps.sh: $out is not two levels below the repo root; the prefix's relative includes would break" >&2
    exit 1
}

# Host tool, straight from source: maps.cpp plus the BSA/DDS readers (no build/host needed).
g++ -O2 -std=gnu++17 -Wall -Wextra -Wno-unused-parameter \
    -I"$out" -Itools/oskc -Itools -Ishared/include -Ithird_party/meshoptimizer/src -Iengine \
    engine/app/ctr/maps.cpp tools/oskc/bsa.cpp tools/oskc/dds.cpp tools/oskc/util.cpp \
    -lz -o "$out/osk-maps"

"$out/osk-maps" "$data" "$list51" "$out/maps51.bin"
