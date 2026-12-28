#!/usr/bin/env bash
# Reuse the SDK setup and shader/app helpers without changing Lab 1's ID.
source "$(dirname "$0")/build.sh"
python3 "$src/shaders2.py"
objects=()
for mode in f2 p2 v2 blade burst1 burst4 burst16; do
    shader "$mode" "$src/primitive.v.pica" "$mode.g.pica"
    objects+=("$mode.o")
done
shader plain "$src/plain.v.pica"
id=$(cat "$src"/{lab2.c,shaders2.py,build2.sh,plain.v.pica,primitive.v.pica} "${objects[@]}" plain.o | sha256sum | cut -c1-16)
app lab2 "-DLAB_ID=\"$id\"" "$src/lab2.c" "${objects[@]}" plain.o
mkdir -p sd21/3ds/OpenSK-Lab21
cp lab2.3dsx sd21/3ds/OpenSK-Lab21/OpenSK-Lab21.3dsx
echo "Lab 2 $id"
