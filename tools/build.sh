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
sh tools/build_deps.sh
# The files of an SDK keep the date of its release, older than what another one built.
cmp -s "$PSPDEV/build.txt" "build/$kind/sdk.txt" || rm -rf "build/$kind"
psp-cmake -S . -B "build/$kind" -DSPOTIPSP_DEVKIT="$dev"
cp "$PSPDEV/build.txt" "build/$kind/sdk.txt"
cmake --build "build/$kind" -j "${BUILD_JOBS:-2}"
# A new SDK that names it otherwise would bring back the wait that never sleeps.
if psp-nm "build/$kind/spotipsp" | grep -q ' T pte_osSemaphoreCancellablePend$'; then
  echo "src/Waits.cpp no longer replaces the wait of the SDK" >&2; exit 1
fi
if ! psp-nm "build/$kind/spotipsp" | grep -q ' T __wrap___errno$'; then
  echo "threads share one errno again" >&2; exit 1
fi
