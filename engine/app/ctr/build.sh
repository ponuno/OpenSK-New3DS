#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
export DEVKITPRO="${DEVKITPRO:-$HOME/dkp-root/opt/devkitpro}"
export PATH="$DEVKITPRO/devkitARM/bin:$DEVKITPRO/tools/bin:$PATH"
out=build/ctr-shared
make -C third_party/opendsp/library -j"$(nproc)" >/dev/null
# The HUD snapshot is written by app.ctr.c and consumed by main.c.
# Never relink a new reader against a stale layout.
if [[ ${1:-} != relink || ! -f $out/shared.o ]] ||
   [[ -n $(find engine/app/ctr engine/hud -maxdepth 1 \
       \( -name '*.patch' -o -name '*.c.inc' -o -name 'skills95_menu.inc' -o -name 'skills95.sh' \
          -o -name 'hud95_state.h' -o -name 'hud95_app.h' -o -name 'hud.h' \) \
       -newer "$out/shared.o" -print -quit) ]]; then
    bash engine/gfx/ctr/check_shared.sh
fi
arm-none-eabi-objcopy --redefine-sym malloc=ctr_malloc --redefine-sym calloc=ctr_calloc \
    --redefine-sym aligned_alloc=ctr_aligned_alloc --redefine-sym realloc=ctr_realloc \
    --redefine-sym free=ctr_free "$out/shared.o" "$out/ctr-shared.o"
picasso -o "$out/surface.shbin" engine/app/ctr/surface.v.pica
(cd "$out" && arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm --set-section-alignment .data=4 surface.shbin surface.o)
arm-none-eabi-gcc -std=gnu11 -O2 -Wall -march=armv6k -mtune=mpcore -mfloat-abi=hard \
    -mtp=soft -mword-relocations -D__3DS__ -DOSK_CTR=1 -specs=3dsx.specs \
    -Iengine -Ishared/include -Ithird_party/opendsp/library/include \
    -I"$DEVKITPRO/libctru/include" -I"$out/generated" -Ibuild/host/generated \
    engine/app/ctr/main.c engine/platform/ctr/*.c engine/gfx/ctr/heaps.c "$out/ctr-shared.o" \
    "$out/surface.o" -Wl,--gc-sections,-Map="$out/logic.map" \
    -Lthird_party/opendsp/library/lib -lopendsp -L"$DEVKITPRO/libctru/lib" -lcitro3d -lctru -lm -o "$out/logic.elf"
arm-none-eabi-size "$out/logic.elf"
arm-none-eabi-nm -S "$out/logic.elf" | awk '
    $4=="hud95_state" { writer=$2 }
    $4=="hud95_previous" { reader=$2 }
    END {
        if (!writer || writer!=reader) {
            print "HUD snapshot size mismatch:",writer,reader > "/dev/stderr"
            exit 1
        }
        print "HUD snapshot sizes match: 0x" writer
    }'
mkdir -p "$out/cia_romfs"
cd "$out"
cp ../../engine/app/ctr/ctr.rsf logic.rsf
smdhtool --create "OpenSK 93" "OpenSK 1.1.1 - New 3DS" "OpenSK 3DS" "$DEVKITPRO/libctru/default_icon.png" logic.smdh
../tools/Project_CTR/makerom/bin/makerom -f cia -target t -rsf logic.rsf \
    -elf logic.elf -icon logic.smdh \
    $(if [[ -f ../banner93/banner.bnr ]]; then echo "-banner ../banner93/banner.bnr"; fi) \
    -o OpenSK93.cia
../tools/ctrtool/ctrtool --contents=logic OpenSK93.cia >ctrtool.log
mv logic.0000.* logic.cxi
sha256sum OpenSK93.cia
