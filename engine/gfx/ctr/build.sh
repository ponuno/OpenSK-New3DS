#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export PATH="$DEVKITPRO/tools/bin:$DEVKITPRO/devkitARM/bin:$PATH"
src=engine/gfx/ctr
app=${APP:-OpenSK}
entry=main
out=build/ctr
if [[ ${2:-} == Riverwood || $app == Riverwood ]]; then
    app=Riverwood10
    entry=river
    out=build/river
fi
copy_data() { # $1 = source romfs dir, $2 = destination dir
    local from="$1" to="$2"
    mkdir -p "$to"
    cp "$from/regions.bin" "$to/regions.bin"
    rm -rf "$to/regions" "$to/rooms"
    cp -r "$from/regions" "$to/regions"
    cp -r "$from/rooms" "$to/rooms"
    rm -f "$to/scene.bin"
    for f in npcs.bin dialogue.bin journal.bin; do
        if [[ -f "$from/$f" ]]; then cp "$from/$f" "$to/$f"; fi
    done
}
if [[ -n ${RW_CAPTURE:-} ]]; then
    [[ $app == Riverwood10 ]] || exit 2
    mkdir -p build/river-check/romfs
    copy_data "$out/romfs" build/river-check/romfs
    out=build/river-check
fi
mkdir -p "$out/romfs" "$out/romfs/rooms" "$out/romfs/regions"
if [[ $# -gt 0 ]]; then
    gcc -O2 -Iengine -Ishared/include -c engine/game/collision.c -o "$out/colworld.o"
    gcc -O2 -Ishared/include -Iengine -c engine/anim/anim.c -o "$out/anim-host.o"
    g++ -std=c++17 -O2 -Iengine -Ishared/include -Itools -Ithird_party/meshoptimizer/src \
        tools/oskc/collision.cpp "$out/colworld.o" "$out/anim-host.o" \
        tools/oskc/{main_ctr,bsa,dds,nif,util,esm_reader,strings_table,terrain_convert,pak_read}.cpp \
        tools/oskc/{anim_build,anim_motion,hkx,hkx_bsa}.cpp \
        third_party/meshoptimizer/src/{simplifier,vfetchoptimizer,vcacheoptimizer}.cpp \
        -lz -o "$out/osk-ctr"
    "$out/osk-ctr" "$1" "${2:-RiverwoodSleepingGiantInn}" "$out/romfs/regions.bin"
fi
test -s "$out/romfs/regions.bin" || { echo "Pass the Skyrim Data directory first"; exit 1; }
for shader in startup world surface cards refine; do
    inputs=("$src/$shader.v.pica")
    if [[ $shader == refine ]]; then inputs+=("$src/refine.g.pica"); fi
    picasso -o "$out/$shader.shbin" "${inputs[@]}"
    (cd "$out" && arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm \
        --set-section-alignment .data=4 "$shader.shbin" "$shader.o")
done
lib="$DEVKITPRO/libctru"
game=()
if [[ $entry == river ]]; then
    ports="$DEVKITPRO/portlibs/3ds"
    game=("$out/refine.o" ${RW_PE_TEST:+-DRW_PE_TEST} ${RW_FX_TEST:+-DRW_FX_TEST} engine/game/{player,collision,settings}.c "$src/heaps.c" engine/anim/anim.c "$src/font_atlas.c"
          -I"$ports/include" "$ports/lib/liblz4.a")
fi
arm-none-eabi-gcc ${RW_CAPTURE:+-DRW_CAPTURE} ${RW_BORDER_TEST:+-DRW_BORDER_TEST} -std=gnu11 -O2 -Wall -Wextra -march=armv6k -mtune=mpcore \
    -mfloat-abi=hard -mtp=soft -mword-relocations -D__3DS__ ${RW_PORTRAITS:+-DRW_PORTRAITS} -specs=3dsx.specs \
    -Iengine -Ishared/include -I"$lib/include" "$src/$entry.c" "${game[@]}" "$out/startup.o" "$out/world.o" "$out/surface.o" "$out/cards.o" -L"$lib/lib" -lcitro3d -lctru -lm \
    -o "$out/$app.elf"
smdhtool --create "$app" "OpenSK PICA200 viewer" "OpenSK 3DS" \
    "$lib/default_icon.png" "$out/$app.smdh"
3dsxtool "$out/$app.elf" "$out/$app.new" --smdh="$out/$app.smdh" --romfs="$out/romfs"
mv "$out/$app.new" "$out/$app.3dsx"
sd="$out/sd/3ds/$app"
mkdir -p "$sd"
3dsxtool "$out/$app.elf" "$sd/$app.3dsx" --smdh="$out/$app.smdh"
copy_data "$out/romfs" "$sd"
