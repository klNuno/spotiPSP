#!/bin/sh
# Builds PPSSPPHeadless 2.0.2 on Linux, without window or sound, with the
# software GPU, and with tools/ppsspp/consoles.patch, which lets it pretend to
# be each PSP. Takes about ten minutes on four cores.
#
#     sh tools/build_emulator.sh build/emulator
#     export PPSSPP_HEADLESS=$PWD/build/emulator/out/PPSSPPHeadless
set -eu
V=2.0.2
SHA=e3d26045861453796908c3319fef7e2ffd55ebe8af269b8dfc903f1206849462
PATCH=$(cd "$(dirname "$0")" && pwd)/ppsspp/consoles.patch
mkdir -p "${1:?folder to build in}" && cd "$1"
[ -f src.tar.xz ] || curl -fsSL -o src.tar.xz "https://github.com/hrydgard/ppsspp/releases/download/v$V/ppsspp-$V.tar.xz"
echo "$SHA  src.tar.xz" | sha256sum -c
[ -d "ppsspp-$V" ] || tar -xJf src.tar.xz
# A tree that has an older patch loses it first: only what changed is compiled.
HAS=ppsspp-$V/.consoles.patch
if ! cmp -s "$PATCH" "$HAS"; then
  [ ! -f "$HAS" ] || patch -d "ppsspp-$V" -p1 -R -s <"$HAS"
  rm -f "$HAS"
  patch -d "ppsspp-$V" -p1 -s <"$PATCH" && cp "$PATCH" "$HAS"
fi
cmake -S "ppsspp-$V" -B b -DCMAKE_BUILD_TYPE=Release -DHEADLESS=ON -DHEADLESS_CROSS=ON -DUSE_DISCORD=OFF -DUSE_MINIUPNPC=OFF \
  -DCMAKE_C_FLAGS=-DGLEW_NO_GLU -DCMAKE_CXX_FLAGS=-DGLEW_NO_GLU -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc"
cmake --build b --target PPSSPPHeadless -j "${BUILD_JOBS:-4}"
mkdir -p out && cp b/PPSSPPHeadless out/ && cp -r "ppsspp-$V/assets" out/
# The link to PPSSPP's own repository, which leads nowhere from here.
rm -f out/assets/debugger/.git
