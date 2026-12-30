#!/bin/sh
set -eu
out=build/native/link.o
mkdir -p $out && rm -f $out/*
flags="-g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -fno-omit-frame-pointer -pthread -ffunction-sections -fdata-sections \
  -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT \
  -DAUDIOCHUNK_TIMEOUT_MS=400 -DRECONNECTION_RETRY_MS=400 -DRECONNECTION_REFUSED_MS=1200 -DKEY_REST_MS=1200 -DKEY_PATIENCE_MS=500 \
  -DSESSION_H -DSHANNONCONNECTION_H -DPLAINCONNECTION_H -DCHUNKEDAUDIOSTREAM_H \
  -Itests -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/support \
  -Ivendor/nanopb -Ivendor/cJSON ${MBEDTLS_CFLAGS:-}"
cspot=vendor/cspot/src support=vendor/cspot/support pids=
for f in tests/link.cpp $cspot/SpotifyTrack.cpp $cspot/MercuryManager.cpp $cspot/MercuryResponse.cpp $cspot/AudioChunkManager.cpp \
  $cspot/AudioChunk.cpp $cspot/Packet.cpp $cspot/TrackReference.cpp $cspot/TimeProvider.cpp $cspot/Utils.cpp $cspot/ConfigJSON.cpp \
  $support/WrappedSemaphore.cpp $support/Crypto.cpp $support/Log.cpp $support/JSONObject.cpp; do
  g++ -std=c++17 $flags -include cstdint -include arpa/inet.h -include tests/fake_session.h -c "$f" -o "$out/$(basename "$f" .cpp).o" & pids="$pids $!"
done
for f in vendor/cJSON/cJSON.c vendor/cspot/generated/protobuf/*.pb.c vendor/nanopb/pb_common.c vendor/nanopb/pb_decode.c vendor/nanopb/pb_encode.c; do
  gcc $flags -c "$f" -o "$out/$(basename "$f" .c).o" & pids="$pids $!"
done
for pid in $pids; do wait "$pid"; done
g++ ${SANITIZE:--fsanitize=address,undefined} -pthread -Wl,--gc-sections $out/*.o ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/link
build/native/link
