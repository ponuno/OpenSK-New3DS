#!/usr/bin/env bash
# Build an isolated makerom: version.h's VER_MINOR=19 hides the title
# component enum (index 1) inside user_settings.c in Project_CTR 0.19.
set -euo pipefail
cd "$(dirname "$0")/../../.."
src=${1:-"$HOME/src/Project_CTR/makerom"}
out=build/tools/makerom113
mkdir -p "$out"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cp -a "$src"/{src,deps,makefile} "$tmp/"
sed -i '/titleVersion\[VER_MINOR\]/s/\[VER_MINOR\]/[1]/g; /titleVersion\[VER_MAJOR\]/s/\[VER_MAJOR\]/[0]/g' "$tmp/src/user_settings.c"
make -C "$tmp" -j4
install -m755 "$tmp/bin/makerom" "$out/makerom"
