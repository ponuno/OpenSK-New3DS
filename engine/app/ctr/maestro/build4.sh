#!/usr/bin/env bash
source "$(dirname "$0")/build.sh"
python3 "$src/shaders4.py"
for mode in clip4 reject4; do
    shader "$mode" "$src/primitive.v.pica" "$mode.g.pica"
done
id=$(cat "$src"/{lab4.c,shaders4.py,build4.sh,primitive.v.pica} clip4.shbin reject4.shbin | sha256sum | cut -c1-16)
app lab4 "-DLAB_ID=\"$id\"" "$src/lab4.c" clip4.o reject4.o
mkdir -p sd4/3ds/OpenSK-Lab4
cp lab4.3dsx sd4/3ds/OpenSK-Lab4/OpenSK-Lab4.3dsx
echo "Lab 4 $id"
