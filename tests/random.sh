#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -Itests/random-stubs ${MBEDTLS_CFLAGS:-} tests/random.cpp src/Random.cpp \
  ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/random
build/native/random
