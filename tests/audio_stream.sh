#!/bin/sh
set -eu
mkdir -p build/native/tremor
tremor=vendor/cspot/bell/tremor
for f in "$tremor"/*.c; do
  case $f in *example*) continue ;; esac
  gcc -g -O1 -w ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -fno-sanitize=shift -I"$tremor" -c "$f" -o "build/native/tremor/$(basename "$f" .c).o" &
done
wait
g++ -std=c++17 -g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -fno-omit-frame-pointer -pthread \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DBELL_USE_MBEDTLS -DUSE_DEFAULT_STDLIB=1 -DMERCURY_MANAGER_H -DCHUNK_WAIT_SLICE_MS=5 -include tests/fake_mercury.h \
  -Itests -Ivendor/cspot/include -Ivendor/cspot/bell/include -I"$tremor" \
  tests/audio_stream.cpp vendor/cspot/src/ChunkedAudioStream.cpp vendor/cspot/src/ChunkedByteStream.cpp \
  vendor/cspot/src/AudioChunk.cpp vendor/cspot/src/Utils.cpp \
  vendor/cspot/bell/src/platform/linux/WrappedSemaphore.cpp \
  vendor/cspot/bell/src/CryptoMBedTLS.cpp vendor/cspot/bell/src/BellLogger.cpp build/native/tremor/*.o \
  ${MBEDTLS_CFLAGS:-} ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/audio_stream
build/native/audio_stream assets/test/320.ogg
