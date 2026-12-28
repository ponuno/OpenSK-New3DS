#!/bin/bash
# Build the standalone LGPL XWMA decoder used by osk-audio and osk-voices.
set -eu
cd "$1/$2-cross"
export PATH="$PWD:$PATH"
case "$2" in
    mac) os=darwin; cpu=aarch64 ;;
    linux) os=linux; cpu=x86_64 ;;
    *) exit 2 ;;
esac
mkdir -p audio
cd audio
cat > ffcc <<'EOF'
#!/bin/bash
args=()
for arg; do
    [[ $arg == -Wl,-dynamic,-search_paths_first ]] || args+=("$arg")
done
exec cross-cc "${args[@]}"
EOF
chmod +x ffcc
export PATH="$PWD:$PATH"
../../ffmpeg-7.1.2/configure --enable-cross-compile --target-os="$os" --arch="$cpu" \
    --cc=ffcc --nm=llvm-nm-20 --cxx=cross-c++ --ar=cross-ar --ranlib=cross-ranlib \
    --disable-stripping --disable-debug --disable-doc --disable-network --disable-autodetect \
    --disable-asm --disable-everything --disable-ffplay --disable-ffprobe \
    --enable-ffmpeg --enable-protocol=pipe --enable-demuxer=xwma \
    --enable-decoder=wmav2,wmapro --enable-encoder=pcm_s16le --enable-muxer=pcm_s16le \
    --enable-filter=aresample,aformat,anull --extra-ldflags=-s
if [ "$os" = linux ]; then
    # glibc's compatibility symbol exists, but modern headers omit sysctl.h.
    sed -i 's/^#define HAVE_SYSCTL 1$/#define HAVE_SYSCTL 0/' config.h
fi
make -j4 ffmpeg
