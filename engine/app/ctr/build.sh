#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
export DEVKITPRO="${DEVKITPRO:-$HOME/dkp-root/opt/devkitpro}"
export PATH="$DEVKITPRO/devkitARM/bin:$DEVKITPRO/tools/bin:$PATH"
out=${CTR_CHECK_OUT:-build/ctr-shared}
export CTR_CHECK_OUT="$out"
make -C third_party/opendsp/library -j"$(nproc)" >/dev/null
# The HUD snapshot is written by app.ctr.c and consumed by main.c.
# Never relink a new reader against a stale layout.
if [[ ${1:-} != relink || ! -f $out/shared.o || engine/audio/mixer.c -nt $out/shared.o || engine/audio/device.h -nt $out/shared.o || engine/dialogue/dialogue.c -nt $out/shared.o ]] ||
    [[ -n $(find engine/gfx/ctr/check_shared.sh engine/asset/{asset_shim,resource}.{c,h} engine/world/world.{c,h} engine/world/pvs_batch164.h engine/app/app.c engine/game/player_body.{c,h} \
         engine/actor/actor.{c,h} engine/app/ctr/rag175.h engine/game/collision.c engine/app/app_vampire.inc.h engine/quest/quest.h \
         engine/platform/ctr/anim148.h engine/audio/audio.{c,h} engine/audio/audio_internal.h engine/dialogue/dialogue.h \
         engine/ui/ui_swf{,_skills}.c engine/core/letters.{c,h} engine/quest/quest.c engine/quest/quest_{ai,app,cond,more,natives}.c engine/quest/{quest_internal,records159,lookups176}.h \
         engine/save/save{,_io}.c engine/save/save.h engine/grass/grass.c engine/app/ctr/{detail127,plants138,profile144}.h \
         engine/app/ctr/catalog188.h engine/ui/ui_swf_{magic,menus}.c -newer "$out/shared.o" -print -quit) ]] ||
   [[ -n $(find engine/app/ctr engine/hud -maxdepth 1 \
       \( -name '*.patch' -o -name '*.c.inc' -o -name 'skills95_menu.inc' -o -name 'skills95.sh' \
           -o -name 'hooks_test93.h' -o -name 'hud95_state.h' -o -name 'hud95_app.h' -o -name 'hud.h' \) \
       -newer "$out/shared.o" -print -quit) ]]; then
    bash engine/gfx/ctr/check_shared.sh
fi
arm-none-eabi-objcopy --redefine-sym malloc=ctr_malloc --redefine-sym calloc=ctr_calloc \
    --redefine-sym aligned_alloc=ctr_aligned_alloc --redefine-sym realloc=ctr_realloc \
    --redefine-sym free=ctr_free "$out/shared.o" "$out/ctr-shared.o"
picasso -o "$out/surface.shbin" engine/app/ctr/surface.v.pica
python3 engine/app/ctr/plants138.py > "$out/plants138.g.pica"
picasso -o "$out/plants138.shbin" engine/app/ctr/plants138.v.pica "$out/plants138.g.pica"
(cd "$out" && arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm --set-section-alignment .data=4 plants138.shbin plants138.o)
picasso -o "$out/palette96.shbin" engine/app/ctr/palette96.v.pica
(cd "$out" && arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm --set-section-alignment .data=4 palette96.shbin palette96.o)
(cd "$out" && arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm --set-section-alignment .data=4 surface.shbin surface.o)
arm-none-eabi-gcc -std=gnu11 -O2 -fno-math-errno -Wall -march=armv6k -mtune=mpcore -mfloat-abi=hard \
    -mtp=soft -mword-relocations -D__3DS__ -DOSK_CTR=1 -specs=3dsx.specs \
    -Iengine -Ishared/include -Ithird_party/opendsp/library/include \
    -I"$DEVKITPRO/libctru/include" -I"$out/generated" -Ibuild/host/generated \
    engine/app/ctr/main.c engine/platform/ctr/*.c engine/gfx/ctr/heaps.c "$out/ctr-shared.o" \
    "$out/surface.o" "$out/palette96.o" "$out/plants138.o" -Wl,--gc-sections,-Map="$out/logic.map" \
    -Wl,--wrap=gspPresentBuffer,--wrap=gspSetEventCallback \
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
cp engine/app/ctr/home96/CREDITS.txt "$out/cia_romfs/CREDITS.txt"
cp engine/app/ctr/font189.txt "$out/cia_romfs/font189.txt"
cd "$out"
cp ../../engine/app/ctr/ctr.rsf logic.rsf
home=../../engine/app/ctr/home96
smdhtool --create "OpenSK: Skyrim" "An open-source engine for The Elder Scrolls V: Skyrim on New Nintendo 3DS" "OpenSK Project" "$home/icon.png" logic.smdh
makerom=../tools/makerom113/makerom
if [[ ! -x $makerom ]]; then makerom=../tools/Project_CTR/makerom/bin/makerom; fi
"$makerom" -f cia -target t -rsf logic.rsf -ver 1072 \
    -elf logic.elf -icon logic.smdh \
    -banner "$home/banner.bnr" \
    -o OpenSK93.cia
../tools/ctrtool/ctrtool --contents=logic OpenSK93.cia >ctrtool.log
grep -Eq 'TitleVersion: +1\.3\.0 \(1072\)' ctrtool.log || {
    echo "Incorrect CIA version; run bash engine/app/ctr/makerom113.sh /path/to/Project_CTR/makerom" >&2
    exit 1
}
mv logic.0000.* logic.cxi
cp OpenSK93.cia OpenSK-Skyrim-New3DS.cia
sha256sum OpenSK93.cia
