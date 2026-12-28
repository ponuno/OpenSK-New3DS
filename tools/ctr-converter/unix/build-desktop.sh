#!/bin/bash
# Run from the repository root on x86-64 Linux. Use an empty, native Linux
# working directory. Requires Python 3.11+, pip, CMake, Ninja, GNU Make,
# llvm-nm-20, curl, zip, xz, tar and squashfs-tools.
set -euo pipefail
repo=$PWD
work=$(realpath "$1")
test -d "$work"
test -z "$(ls -A "$work")" || { echo "Use an empty build directory" >&2; exit 1; }
python3 tools/ctr-converter/package_unix.py
cd "$work"
fetch() {
    curl --retry 3 -fsSL "$2" -o "$1"
    printf '%s  %s\n' "$3" "$1" | sha256sum -c -
}
py=https://github.com/astral-sh/python-build-standalone/releases/download/20261215/cpython-3.12.16%2B20261215
fetch linux.tar.gz "$py-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz" 482ab7e324d42b0701f9ae88a8a86e9591b84a9a89d69e91d760796474609aad
fetch mac.tar.gz "$py-aarch64-apple-darwin-install_only_stripped.tar.gz" 608715a9847420a9928bdf8d2fb8138b85fdd688880a5f957c25513160597255
fetch z.tar.gz https://zlib.net/fossils/zlib-1.3.1.tar.gz 9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23
fetch ffmpeg.tar.xz https://ffmpeg.org/releases/ffmpeg-7.1.2.tar.xz 089bc60fb59d6aecc5d994ff530fd0dcb3ee39aa55867849a2bbc4e555f9c304
fetch runtime https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64 617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46
curl -fsSL https://raw.githubusercontent.com/AppImage/type2-runtime/main/LICENSE -o runtime.txt
for lib in tcl tk; do
    curl -fsSL "https://raw.githubusercontent.com/tcltk/$lib/core-9-0-5/license.terms" -o "$lib.txt"
done
tar xf ffmpeg.tar.xz
tar xf z.tar.gz
mkdir linux mac
tar xf linux.tar.gz -C linux
tar xf mac.tar.gz -C mac
python3 -m pip install --target zig ziglang==0.14.1
deps=(numpy==2.5.5 pillow==13.0.0 etcpak==0.9.15 texture2ddecoder==1.0.6 archspec==0.2.9)
linux/python/bin/python3 -m pip install --only-binary=:all: "${deps[@]}"
linux/python/bin/python3 -m pip install --only-binary=:all: --platform macosx_12_0_arm64 \
    --target mac/python/lib/python3.12/site-packages "${deps[@]}"
cd "$repo"
for platform in linux mac; do
    bash tools/ctr-converter/unix/cross-desktop.sh build/unix125/src "$work" "$platform"
    bash tools/ctr-converter/unix/audio-desktop.sh "$work" "$platform"
    "$work/linux/python/bin/python3" tools/ctr-converter/package_desktop.py "$work" "$platform"
done
