#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -fno-omit-frame-pointer -pthread \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT \
  -DMERCURY_MANAGER_H -DSESSION_H -DSPOTIFYTRACK_H -include tests/fake_track.h \
  -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/support \
  -Ivendor/nanopb -Ivendor/cJSON \
  tests/player.cpp vendor/cspot/src/SpircController.cpp vendor/cspot/src/Player.cpp vendor/cspot/src/MercuryResponse.cpp \
  vendor/cspot/src/PlayerState.cpp vendor/cspot/src/TrackReference.cpp \
  vendor/cspot/src/TimeProvider.cpp vendor/cspot/src/Utils.cpp vendor/cspot/src/ConfigJSON.cpp \
  vendor/cspot/support/Log.cpp vendor/cspot/support/JSONObject.cpp \
  vendor/cJSON/cJSON.c \
  vendor/cspot/generated/protobuf/spirc.pb.c vendor/cspot/generated/protobuf/mercury.pb.c vendor/nanopb/pb_common.c \
  vendor/nanopb/pb_decode.c vendor/nanopb/pb_encode.c \
  -o build/native/player
build/native/player
