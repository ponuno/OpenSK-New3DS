#!/usr/bin/env bash
# Compile the shared OpenSK engine for ARM11 without a mock host or Vita SDK.
# A relocatable link exposes missing backend symbols; it is not a runnable CIA.
set -euo pipefail
cd "$(dirname "$0")/../../.."
export DEVKITPRO="${DEVKITPRO:-$HOME/dkp-root/opt/devkitpro}"
export PATH="$DEVKITPRO/devkitARM/bin:$PATH"
out=${CTR_CHECK_OUT:-build/ctr-shared}
mkdir -p "$out"
export out
mkdir -p "$out/generated"
cmake -DSRC="$PWD" -DOUT="$PWD/$out/generated/osk_build_id.h" -P cmake/build_id.cmake
# Dump 96: the optional rooms lookup overwrites the environment entry.
# Apply only to the generated CTR input; retire when upstream fixes the log.
tr -d '\r' < engine/app/app.c > "$out/app.orig.c"
patch --batch --fuzz=0 -o "$out/app.ctr.c" "$out/app.orig.c" < engine/app/ctr/env-size.patch
patch --batch --fuzz=0 "$out/app.ctr.c" < engine/app/ctr/no-casters.patch
patch --batch --fuzz=0 "$out/app.ctr.c" < engine/app/ctr/audio-mem.patch
patch --batch --fuzz=0 "$out/app.ctr.c" < engine/app/ctr/sky-maps.patch
patch --batch --fuzz=0 "$out/app.ctr.c" < engine/app/ctr/hooks93.patch
patch --batch --fuzz=0 "$out/app.ctr.c" < engine/app/ctr/maps95-app.patch
patch --batch --fuzz=0 "$out/app.ctr.c" < engine/app/ctr/horizon96.patch
{
    for dir in $(sed -nE 's/^osk_add_module\(([a-z_]+)[ )].*/\1/p' engine/CMakeLists.txt); do
        [[ $dir == gfx ]] && continue
        find "engine/$dir" -maxdepth 1 -name '*.c'
    done
    find engine/app -maxdepth 1 -name '*.c'
    echo third_party/shadowforge/sf_core.c
} | sort -u > "$out/sources"
bash engine/app/ctr/skills95.sh "$out"
compile() {
    local src=$1 obj="$out/${1//\//_}.o"
    local extra=()
    # Select before substituting the patched CTR sources. Keep normal FP
    # semantics: quest conditions and collision tests rely on them.
    case "$src" in
        engine/world/*.c|engine/app/*.c|engine/actor/*.c|engine/quest/*.c|engine/combat/*.c|engine/game/player_body.c)
            extra=(-O2);;
    esac
    if [[ $src == engine/app/app.c ]]; then src=$out/app.ctr.c; extra+=(-iquote engine/app); fi
    case "$src" in engine/ui/ui_box.c|engine/ui/ui_swf_skills.c) src="$out/${src##*/}";; esac
    local buttons="engine/app/ctr/buttons93-${src##*/}.patch"
    if [[ $src == engine/actor/actor.c ]]; then buttons=engine/app/ctr/maps95-actor.patch; fi
    if [[ $src == engine/game/player_body.c ]]; then buttons=engine/app/ctr/editor95-pose.patch; fi
    if [[ $src == engine/asset/resource.c ]]; then buttons=engine/app/ctr/editor95-memory.patch; fi
    if [[ -f $buttons ]]; then
        local copy="$out/${src##*/}"
        tr -d '\r' < "$src" > "$copy" || return 1
        patch --batch --fuzz=0 "$copy" < "$buttons" || return 1
        extra+=(-iquote "${src%/*}")
        src=$copy
    fi
    # Headless controller adapters need access to the menu-local actions.
    local probe="engine/app/ctr/${src##*/}.inc"
    if [[ -f $probe ]]; then
        local tmp="$out/${src##*/}"
        if [[ $src != "$tmp" ]]; then tr -d '\r' < "$src" > "$tmp"; fi
        if [[ $src == engine/ui/ui_craft_magic.c ]]; then
            patch --batch --fuzz=0 "$tmp" < engine/app/ctr/alchemy.patch || return 1
        fi
        printf '\n' >> "$tmp"
        cat "$probe" >> "$tmp"
        src=$tmp
    fi
    if [[ $src == engine/asset/stream.c ]]; then extra=(-Iengine/gfx/ctr/compat); fi
    rm -f "$obj"
    arm-none-eabi-gcc -std=gnu11 -Os -march=armv6k -mtune=mpcore -mfloat-abi=hard \
        -mtp=soft -mword-relocations -D__3DS__ -DOSK_CTR=1 -ffunction-sections -fdata-sections \
        "${extra[@]}" -Iengine -Ishared/include -I"$out/generated" -Ibuild/host/generated -I"$DEVKITPRO/libctru/include" \
        -I"$DEVKITPRO/portlibs/3ds/include" -c "$src" -o "$obj" >"$obj.log" 2>&1 ||
        { echo "$src"; head -5 "$obj.log"; return 1; }
}
export -f compile
echo "ARM11: $(wc -l < "$out/sources") sources, base $(git rev-parse --short HEAD)"
xargs -P6 -n1 bash -c 'compile "$1"' _ < "$out/sources"
grep -h 'warning:' "$out"/*.o.log || true
sed -e 's|/|_|g' -e "s|^|$out/|" -e 's/$/.o/' "$out/sources" > "$out/objects"
arm-none-eabi-ld -r @"$out/objects" -o "$out/shared.o"
arm-none-eabi-size "$out/shared.o"
arm-none-eabi-nm "$out/shared.o" | grep -E ' T osk_app_(frame|init)$'
arm-none-eabi-nm -u "$out/shared.o" > "$out/undefined.txt"
echo "Unresolved symbols (including libc): $out/undefined.txt"
