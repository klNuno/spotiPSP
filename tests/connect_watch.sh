#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -Itests/watch-stubs -Iinclude -Ivendor/cspot/include -Ivendor/cspot/bell/include -Ivendor/cspot/bell/cJSON \
  tests/connect_watch.cpp src/ConnectWatch.cpp vendor/cspot/src/ApResolve.cpp vendor/cspot/bell/src/BellLogger.cpp \
  vendor/cspot/bell/cJSON/cJSON.c -o build/native/connect_watch
build/native/connect_watch
