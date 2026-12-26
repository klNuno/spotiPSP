#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -Iinclude tests/browse_cache.cpp src/BrowseCache.cpp -o build/native/browse_cache
build/native/browse_cache
