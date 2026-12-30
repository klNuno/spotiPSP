#!/bin/sh
set -eu
mkdir -p build/native
gcc -g -O1 -fsanitize=address,undefined -c vendor/cJSON/cJSON.c -o build/native/lyrics-cjson.o
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude -Ivendor/cJSON \
  tests/lyrics.cpp src/Lyrics.cpp build/native/lyrics-cjson.o -o build/native/lyrics
build/native/lyrics
