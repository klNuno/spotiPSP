#!/bin/sh
set -eu
mkdir -p build/native
tremor=vendor/cspot/bell/tremor
gcc -g -O1 -w -fsanitize=address,undefined -fno-sanitize-recover=all -fno-sanitize=shift,signed-integer-overflow -I"$tremor" \
  tests/vorbis.c $(ls "$tremor"/*.c | grep -v example) -lm -o build/native/vorbis
build/native/vorbis $(sed -n 's/.*{96,.*{320.*/&/p' src/HardwareTest.cpp | grep -o '"[^"]*.ogg",0x[0-9a-f]*' | tr -d '"' | tr , ' ')
