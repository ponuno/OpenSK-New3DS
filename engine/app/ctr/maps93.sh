#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
data=${1:-"/mnt/c/Program Files (x86)/Steam/steamapps/common/Skyrim/Data"}
out=${2:-build/ctr93}
mkdir -p "$out"
# Preserve the world and menu texture keys, and collect new effect, armour
# and weapon references even when a converter writes its lists in scratch.
{
    cat build/ctr92/list92.txt
    find "$out" -type f \( -iname '*textures*.txt' -o -iname '*_tex.txt' -o -name tex_all.txt \) \
        ! -iname '*report*' -exec cat {} +
} | tr -d '\r' | sed 's/^[[:space:]]*//;s/[[:space:]]*$//' |
    grep -iE '\.dds$' | LC_ALL=C sort -u > "$out/list93.txt"
build/ctr51/osk-maps "$data" "$out/list93.txt" "$out/maps93.bin"
python3 engine/app/ctr/index58.py "$out/maps93.bin" "$out/maps93.idx"
