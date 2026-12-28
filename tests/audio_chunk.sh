#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DBELL_USE_MBEDTLS -DUSE_DEFAULT_STDLIB=1 \
  -Ivendor/cspot/include -Ivendor/cspot/bell/include \
  tests/audio_chunk.cpp vendor/cspot/src/AudioChunk.cpp vendor/cspot/src/Utils.cpp \
  vendor/cspot/bell/src/platform/linux/WrappedSemaphore.cpp \
  vendor/cspot/bell/src/CryptoMBedTLS.cpp \
  ${MBEDTLS_CFLAGS:-} ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/audio_chunk
build/native/audio_chunk
