#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  \
  -Ivendor/cspot/include -Ivendor/cspot/support \
  tests/audio_chunk.cpp vendor/cspot/src/AudioChunk.cpp vendor/cspot/src/Utils.cpp \
  vendor/cspot/support/WrappedSemaphore.cpp \
  vendor/cspot/support/Crypto.cpp \
  ${MBEDTLS_CFLAGS:-} ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/audio_chunk
build/native/audio_chunk
