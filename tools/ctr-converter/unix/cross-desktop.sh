#!/bin/bash
# Build the desktop tools from package_unix.py's source tree using Zig.
set -eu
src=$(realpath "$1")
work=$(realpath "$2")
zig="$work/zig/ziglang/zig"
case "$3" in
    mac) target=aarch64-macos.12.0; system=Darwin; cpu=arm64 ;;
    linux) target=x86_64-linux-gnu.2.28; system=Linux; cpu=x86_64 ;;
    *) exit 2 ;;
esac
mkdir -p "$work/$3-cross"
cd "$work/$3-cross"
work=$PWD
export PATH="$work:$PATH"
for cc in cc c++ ar ranlib; do
    args=""
    if [[ $cc == c* ]]; then args="-target $target"; fi
    printf '#!/bin/sh\nexec "%s" %s %s "$@"\n' "$zig" "$cc" "$args" >"cross-$cc"
    chmod +x "cross-$cc"
done
z="$work/zlib-1.3.1"
if [ ! -f "$z/libz.a" ]; then
    tar xf ../z.tar.gz
    (cd "$z" && CC=cross-cc AR=cross-ar RANLIB=cross-ranlib ./configure --static && make -j5 libz.a)
fi
cmake -S "$src" -B obj -G Ninja -DCMAKE_SYSTEM_NAME="$system" \
    -DCMAKE_SYSTEM_PROCESSOR="$cpu" -DCMAKE_OSX_ARCHITECTURES= -DCMAKE_OSX_SYSROOT= \
    -DCMAKE_C_COMPILER="$work/cross-cc" -DCMAKE_CXX_COMPILER="$work/cross-c++" \
    -DCMAKE_AR="$work/cross-ar" -DCMAKE_RANLIB="$work/cross-ranlib" \
    -DCMAKE_DISABLE_FIND_PACKAGE_OpenMP=ON -DZLIB_INCLUDE_DIR="$z" -DZLIB_LIBRARY="$z/libz.a" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG -s" -DCMAKE_INSTALL_PREFIX="$work/tools"
cmake --build obj -j5
cmake --install obj
