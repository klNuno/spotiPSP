#!/bin/sh
set -eu
: "${PSPDEV:?Set PSPDEV to your PSPDEV installation}"
export PATH="$PSPDEV/bin:$PATH"
kind=${1:-release}
case "$kind" in
  release) dev=OFF ;;
  dev) dev=ON ;;
  *) echo "usage: tools/build.sh [release|dev]" >&2; exit 2 ;;
esac
psp-cmake -S . -B "build/$kind" -DSPOTIPSP_DEVKIT="$dev"
cmake --build "build/$kind" -j "${BUILD_JOBS:-2}"
