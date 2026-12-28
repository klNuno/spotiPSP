#!/bin/sh
set -eu
out=build/native/audio_stream.o
mkdir -p $out && rm -f $out/*
tremor=vendor/cspot/bell/tremor cspot=vendor/cspot/src bell=vendor/cspot/bell/src pids=
flags="-g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -pthread"
# Without unwind tables, as on the PSP: an exception does not cross the decoder.
for f in "$tremor"/*.c; do
  case $f in *example*) continue ;; esac
  gcc $flags -w -fno-sanitize=shift -fno-asynchronous-unwind-tables -fno-exceptions -I"$tremor" -c "$f" -o "$out/$(basename "$f" .c).o" & pids="$pids $!"
done
for f in tests/audio_stream.cpp $cspot/ChunkedAudioStream.cpp $cspot/ChunkedByteStream.cpp $cspot/AudioChunk.cpp $cspot/Utils.cpp \
  $bell/platform/linux/WrappedSemaphore.cpp $bell/CryptoMBedTLS.cpp $bell/BellLogger.cpp; do
  g++ -std=c++17 $flags -fno-omit-frame-pointer -ffunction-sections -fdata-sections -include cstdint -include arpa/inet.h \
    -DBELL_USE_MBEDTLS -DUSE_DEFAULT_STDLIB=1 -DMERCURY_MANAGER_H -DCHUNK_WAIT_SLICE_MS=5 -include tests/fake_mercury.h \
    -Itests -Ivendor/cspot/include -Ivendor/cspot/bell/include -I"$tremor" ${MBEDTLS_CFLAGS:-} -c "$f" -o "$out/$(basename "$f" .cpp).o" & pids="$pids $!"
done
for pid in $pids; do wait "$pid"; done
g++ ${SANITIZE:--fsanitize=address,undefined} -pthread -Wl,--gc-sections $out/*.o ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/audio_stream
build/native/audio_stream assets/test/320.ogg
