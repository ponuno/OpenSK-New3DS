#!/usr/bin/env bash
source "$(dirname "$0")/build.sh"
python3 "$src/shaders6.py" > grass6.g.pica
shader wind6 "$src/wind6.v.pica"
shader grass6 "$src/primitive.v.pica" grass6.g.pica
id=$(cat "$src"/{lab6.c,assets6.h,shaders6.py,build6.sh,wind6.v.pica,primitive.v.pica} wind6.shbin grass6.shbin | sha256sum | cut -c1-16)
app lab6 "-DLAB_ID=\"$id\"" -I../../shared/include "$src/lab6.c" wind6.o grass6.o
mkdir -p sd6/3ds/OpenSK-Lab6
cp lab6.3dsx sd6/3ds/OpenSK-Lab6/OpenSK-Lab6.3dsx
echo "Lab 6 $id"
