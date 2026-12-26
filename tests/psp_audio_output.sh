#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -pthread \
  -Itests/audio_stubs -Iinclude -Ivendor/cspot/include -Ivendor/cspot/bell/include \
  tests/psp_audio_output.cpp src/PspAudio.cpp -o build/native/psp_audio_output
build/native/psp_audio_output
