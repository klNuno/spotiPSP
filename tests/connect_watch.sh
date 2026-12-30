#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -Itests/watch-stubs -Iinclude -Ivendor/cspot/include -Ivendor/cspot/support -Ivendor/cJSON \
  tests/connect_watch.cpp src/ConnectWatch.cpp vendor/cspot/src/ApResolve.cpp vendor/cspot/support/Log.cpp \
  vendor/cJSON/cJSON.c -o build/native/connect_watch
build/native/connect_watch
