#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/../../.."
out=build/ctr57
mkdir -p "$out"
build/host/tools/oskc/osk-world --data "${1:-/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data}" \
    --world Tamriel --whole --no-lod --no-tree-lod --no-grass --out "$out/world_tamriel.osk"
