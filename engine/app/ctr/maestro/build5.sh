#!/usr/bin/env bash
source "$(dirname "$0")/build.sh"
python3 "$src/shaders5.py"
shader mesh5 "$src/mesh5.v.pica"
for mode in expand5 cull5; do
    shader "$mode" "$src/instance5.v.pica" "$mode.g.pica"
done
id=$(cat "$src"/{lab5.c,shaders5.py,build5.sh,mesh5.v.pica,instance5.v.pica} mesh5.shbin expand5.shbin cull5.shbin | sha256sum | cut -c1-16)
app lab5 "-DLAB_ID=\"$id\"" "$src/lab5.c" mesh5.o expand5.o cull5.o
mkdir -p sd51/3ds/OpenSK-Lab51
cp lab5.3dsx sd51/3ds/OpenSK-Lab51/OpenSK-Lab51.3dsx
echo "Lab 5.1 $id"
