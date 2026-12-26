#!/usr/bin/env bash
# build/ctr58: the ctr57 whole-Tamriel world meshes plus the ctr45 interiors meshes.
# The combined list (build/ctr57/meshes_needed.txt + build/ctr45/interiors_meshes_needed.txt,
# sorted unique) is converted to meshes.osk and collision.osk by the upstream host tools, then
# maps58.bin is baked by the prebuilt build/ctr51/osk-maps from the combined texture list (the
# meshes' build/ctr58/textures_referenced.txt + build/ctr57/textures_needed.txt). Writes only
# build/ctr58; every earlier output is a read-only input.
#
# Usage: bash engine/app/ctr/world58.sh [Skyrim LE Data dir]
set -euo pipefail
cd "$(dirname "$0")/../../.."

# The host tools and osk-maps are WSL-built ELF binaries: re-exec under WSL from Git Bash.
# MSYS_NO_PATHCONV keeps Git Bash from rewriting the /mnt/c path into a Windows one.
if [[ $(uname -s) != Linux ]]; then
    if command -v wsl.exe >/dev/null 2>&1; then
        root=$(pwd -W | sed -e 's|^\([A-Za-z]\):|/mnt/\L\1|' -e 's|\\|/|g')
        exec env MSYS_NO_PATHCONV=1 wsl.exe -e bash -lc 'cd "$1" && shift && exec bash engine/app/ctr/world58.sh "$@"' _ "$root" "$@"
    fi
    echo "world58.sh: no WSL; run under WSL/Linux (the host tools are ELF binaries)" >&2
    exit 1
fi

data=${1:-}
if [[ -z $data ]]; then
    for d in "/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data" \
             "/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"; do
        [[ -d $d ]] && data=$d && break
    done
fi
[[ -n $data ]] || { echo "world58.sh: Skyrim LE Data dir not found; pass it as \$1" >&2; exit 1; }

out=build/ctr58
bin=build/host/tools/oskc
maps=build/ctr51/osk-maps
mkdir -p "$out"

for f in build/ctr57/meshes_needed.txt build/ctr45/interiors_meshes_needed.txt \
         build/ctr57/textures_needed.txt "$bin/osk-mesh" "$bin/osk-collision" "$maps"; do
    [[ -f $f ]] || { echo "world58.sh: $f missing" >&2; exit 1; }
done

# Combined mesh list: the ctr57 world's meshes + the ctr45 interiors' meshes, sorted unique.
sort -u build/ctr57/meshes_needed.txt build/ctr45/interiors_meshes_needed.txt > "$out/combined58.txt"

# meshes.osk; also writes textures_referenced.txt, meshes_nonrender.txt and meshes_report.txt/.json
# into --outdir.
"$bin/osk-mesh" --outdir "$out" --data "$data" --list "$out/combined58.txt" \
    --out "$out/meshes.osk" --threads 5

# collision.osk from the same list.
"$bin/osk-collision" --data "$data" --list "$out/combined58.txt" \
    --out "$out/collision.osk" --report "$out/collision_report" --threads 5

# Combined texture list: the meshes' referenced textures + the world's terrain/LOD textures.
sort -u "$out/textures_referenced.txt" build/ctr57/textures_needed.txt > "$out/list58.txt"

# maps58.bin with the prebuilt osk-maps (normal maps and derived textures skipped by the tool).
"$maps" "$data" "$out/list58.txt" "$out/maps58.bin"
