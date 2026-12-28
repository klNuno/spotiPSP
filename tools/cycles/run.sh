#!/bin/sh
# Estimated Allegrex cost of the decoder and the equalizer: sh tools/cycles/run.sh <dir with bench-*.ogg>
# -O3 as in CMakeLists.txt; OPT and CFLAGS_EXTRA change the compiler options, PROFILE=1 lists the hottest functions.
set -eu
: "${PSPDEV:?Set PSPDEV to your PSPDEV installation}"
cd "$(dirname "$0")/../.."
audio=${1:-build/audio}
out=${OUT:-build/cycles}
tremor=${TREMOR:-vendor/cspot/bell/tremor}
mkdir -p "$out"
sim=build/cycles/sim; mkdir -p build/cycles
[ "$sim" -nt tools/cycles/sim.cpp ] || g++ -std=c++17 -O2 -o "$sim" tools/cycles/sim.cpp
for f in "$tremor"/*.c; do case $f in *example*) ;; *) set -- "$@" "$f" ;; esac; done
[ $# -gt 0 ] && case $1 in *.c) ;; *) shift ;; esac
"$PSPDEV/bin/psp-gcc" ${OPT:--O3} -G0 -I"$tremor" ${CFLAGS_EXTRA:-} -ffunction-sections -fdata-sections -Wl,--gc-sections -nostartfiles -nodefaultlibs -Wl,-e,_start -Wl,-Ttext=0x08900000 \
  -o "$out/decode.elf" tools/cycles/runtime.c tools/cycles/decode.c "$@" -lm -lc -lgcc 2>"$out/link.log" || { cat "$out/link.log" >&2; exit 1; }
"$PSPDEV/bin/psp-g++" -std=gnu++17 ${OPT:--O3} -G0 -fno-exceptions -fno-rtti -Iinclude ${CFLAGS_EXTRA:-} -ffunction-sections -fdata-sections -Wl,--gc-sections -nostartfiles -nodefaultlibs -Wl,-e,_start -Wl,-Ttext=0x08900000 \
  -o "$out/equalizer.elf" -x c++ tools/cycles/equalizer.cpp -x c tools/cycles/runtime.c -lm -lc -lgcc 2>"$out/link.log" || { cat "$out/link.log" >&2; exit 1; }
for rate in 96 160 320; do
  ( PCM="$out/$rate.pcm" "$sim" "$out/decode.elf" "$audio/bench-$rate.ogg" > "$out/$rate.txt" ) &
done
wait
for rate in 96 160 320; do echo "== $rate kbit/s"; cat "$out/$rate.txt"; done
"$sim" "$out/equalizer.elf"
