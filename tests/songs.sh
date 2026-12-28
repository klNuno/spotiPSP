#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -Iinclude tests/songs.cpp src/Songs.cpp src/ListStore.cpp -o build/native/songs
dir=$(mktemp -d); trap 'rm -rf "$dir"' EXIT
here=$PWD; cd "$dir"; "$here/build/native/songs"
