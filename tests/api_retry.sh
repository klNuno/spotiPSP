#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint \
  -Itests/api-stubs -Iinclude -Ivendor/cspot/include -Ivendor/cspot/support \
  -Ivendor/cJSON \
  tests/api_retry.cpp src/API.cpp vendor/cspot/support/Log.cpp \
  -o build/native/api_retry
build/native/api_retry
