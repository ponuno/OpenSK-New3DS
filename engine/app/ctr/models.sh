#!/usr/bin/env bash
# Generate the mesh pak for the CTR 51-cell test (Test51) from build/ctr45/combined45.txt.
set -euo pipefail
cd "$(dirname "$0")/../../.."
data=${1:-"/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"}
out=build/ctr51
bin=build/host/tools/oskc
mkdir -p "$out"
"$bin/osk-mesh" --outdir "$out" --data "$data" --list build/ctr45/combined45.txt \
    --out "$out/meshes.osk" --threads 5
