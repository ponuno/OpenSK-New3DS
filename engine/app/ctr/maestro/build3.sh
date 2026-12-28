#!/usr/bin/env bash
source "$(dirname "$0")/build.sh"
python3 "$src/shapes3.py"
shader indexed "$src/indexed.v.pica"
shader plain "$src/plain.v.pica"
shader packed "$src/packed.v.pica"
objects=(indexed.o plain.o packed.o)
for mode in cards fan strip grid cardssolid fansolid stripsolid gridsolid; do
    shader "$mode" "$src/primitive.v.pica" "$mode.g.pica"
    objects+=("$mode.o")
done
id=$(cat "$src"/{lab3.c,shapes3.py,build3.sh,indexed.v.pica,primitive.v.pica} shapes3.h "${objects[@]}" | sha256sum | cut -c1-16)
app lab3 "-DLAB_ID=\"$id\"" -I. -I../../shared/include "$src/lab3.c" "${objects[@]}"
mkdir -p sd32/3ds/OpenSK-Lab32
cp lab3.3dsx sd32/3ds/OpenSK-Lab32/OpenSK-Lab32.3dsx
echo "Lab 3 $id"
