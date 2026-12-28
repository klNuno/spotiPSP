#!/bin/sh
set -eu
mkdir -p build/native
tremor=vendor/cspot/bell/tremor
gcc -g -O2 -w -fsanitize=address,undefined -fno-sanitize-recover=all -fno-sanitize=shift,signed-integer-overflow -I"$tremor" \
  tests/vorbis.c $(ls "$tremor"/*.c | grep -v -e example -e framing) -lm -Wl,--wrap=malloc,--wrap=calloc -o build/native/vorbis
files=$(sed -n 's/.*{96,.*{320.*/&/p' src/HardwareTest.cpp | grep -o '"[^"]*.ogg",0x[0-9a-f]*' | tr -d '"' | tr , ' ')
# Close to the console: its player has a stack of 128 KB, which the sanitizers widen, and no block of 16 MB.
export ASAN_OPTIONS=allocator_may_return_null=1:max_allocation_size_mb=16
ulimit -s 256
jobs=
for series in ${VORBIS_SERIES:-0 1 2 3 4 5 6 7}; do
  VORBIS_SERIES=$series timeout 120 build/native/vorbis $files >"build/native/vorbis$series.log" 2>&1 &
  jobs="$jobs $series:$!"
done
failed=0
for job in $jobs; do
  log=build/native/vorbis${job%%:*}.log
  wait "${job#*:}" && continue
  failed=1
  echo "FAIL vorbis, VORBIS_SERIES=${job%%:*} $(grep -a -o 'damage [0-9]*' "$log" | tail -1)"
  tr '\r' '\n' <"$log" | grep -a -v '^damage' | head -30
done
[ $failed = 0 ] && cat build/native/vorbis*.log | grep -a -o 'PASS.*'
exit $failed
