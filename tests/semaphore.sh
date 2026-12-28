#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -pthread \
  -Ivendor/cspot/bell/include \
  tests/semaphore.cpp vendor/cspot/bell/src/platform/linux/WrappedSemaphore.cpp \
  -o build/native/semaphore
build/native/semaphore
