#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../../.."
if [[ -z ${DEVKITPRO:-} && ! -d $HOME/devkitpro ]]; then
    export DEVKITPRO="$HOME/dkp-root/opt/devkitpro"
fi
export DEVKITPRO="${DEVKITPRO:-$HOME/devkitpro}"
export PATH="$DEVKITPRO/devkitARM/bin:$DEVKITPRO/tools/bin:$PATH"
mkdir -p build/ctr-maestro
cd build/ctr-maestro
src=../../engine/app/ctr/maestro
shader() {
    local name=$1
    shift
    picasso -o "$name.shbin" "$@"
    arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm --set-section-alignment .data=4 "$name.shbin" "$name.o"
}
app() {
    local name=$1
    shift
    arm-none-eabi-gcc -std=gnu11 -O2 -Wall -Wextra -Werror -march=armv6k -mtune=mpcore \
    -mfloat-abi=hard -mtp=soft -mword-relocations -D__3DS__ -specs=3dsx.specs \
    -I"$DEVKITPRO/libctru/include" "$@" \
    -L"$DEVKITPRO/libctru/lib" -lcitro3d -lctru -lm -o "$name.elf"
    3dsxtool "$name.elf" "$name.3dsx"
}
shader probe "$src/probe.v.pica"
app maestro "$src/probe.c" probe.o
shader primitive "$src/primitive.v.pica" "$src/primitive.g.pica"
app primitive "$src/primitive.c" primitive.o

# Give the same emitter three different input layouts.
for mode in fixed point variable; do
    case $mode in
        fixed) layout='fixed c3 c0 3'; inputs='c0 c1 c2';;
        point) layout='point c0'; inputs='v0 v1 v2';;
        variable) layout='variable c4 2'; inputs='c1 c2 c3';;
    esac
    read -r a b c <<< "$inputs"
    sed -e "s/@layout/$layout/;s/@a/$a/g;s/@b/$b/g;s/@c/$c/g" \
        "$src/lab.g.pica.in" > "$mode.g.pica"
    shader "$mode" "$src/primitive.v.pica" "$mode.g.pica"
done
id=$(cat "$src"/{lab.c,lab.g.pica.in,primitive.v.pica,build.sh} fixed.shbin point.shbin variable.shbin | sha256sum | cut -c1-16)
app lab "-DLAB_ID=\"$id\"" "$src/lab.c" fixed.o point.o variable.o
mkdir -p sd/3ds/OpenSK-Lab
cp lab.3dsx sd/3ds/OpenSK-Lab/OpenSK-Lab.3dsx
sha256sum lab.3dsx maestro.3dsx primitive.3dsx > SHA256SUMS
echo "Lab $id: build/ctr-maestro/sd/3ds/OpenSK-Lab"
