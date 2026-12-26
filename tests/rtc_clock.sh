#!/bin/sh
set -eu
mkdir -p build/native
clock_source=
if [ -f src/PspClock.cpp ]; then clock_source=src/PspClock.cpp; fi
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -Itests/rtc-stubs tests/rtc_clock.cpp $clock_source -o build/native/rtc_clock
build/native/rtc_clock
