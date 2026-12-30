#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -fno-omit-frame-pointer -pthread \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DMERCURY_MANAGER_H -DCHUNK_WAIT_SLICE_MS=5 -include tests/fake_mercury.h \
  -Itests -Ivendor/cspot/include -Ivendor/cspot/support \
  tests/read_ahead.cpp vendor/cspot/src/ChunkedByteStream.cpp vendor/cspot/src/AudioChunk.cpp vendor/cspot/src/Utils.cpp \
  vendor/cspot/support/WrappedSemaphore.cpp vendor/cspot/support/Crypto.cpp \
  vendor/cspot/support/Log.cpp \
  ${MBEDTLS_CFLAGS:-} ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/read_ahead
build/native/read_ahead
