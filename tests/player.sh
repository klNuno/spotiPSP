#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -fno-omit-frame-pointer -pthread \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT -DUSE_DEFAULT_STDLIB=1 \
  -DMERCURY_MANAGER_H -DSESSION_H -DSPOTIFYTRACK_H -include tests/fake_track.h \
  -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/bell/include \
  -Ivendor/cspot/bell/nanopb -Ivendor/cspot/bell/cJSON \
  tests/player.cpp vendor/cspot/src/SpircController.cpp vendor/cspot/src/Player.cpp vendor/cspot/src/MercuryResponse.cpp \
  vendor/cspot/src/PlayerState.cpp vendor/cspot/src/TrackReference.cpp \
  vendor/cspot/src/TimeProvider.cpp vendor/cspot/src/Utils.cpp vendor/cspot/src/ConfigJSON.cpp \
  vendor/cspot/bell/src/BellLogger.cpp vendor/cspot/bell/src/NanoPBHelper.cpp vendor/cspot/bell/src/JSONObject.cpp \
  vendor/cspot/bell/cJSON/cJSON.c \
  vendor/cspot/generated/protobuf/spirc.pb.c vendor/cspot/generated/protobuf/mercury.pb.c vendor/cspot/bell/nanopb/pb_common.c \
  vendor/cspot/bell/nanopb/pb_decode.c vendor/cspot/bell/nanopb/pb_encode.c \
  -o build/native/player
build/native/player
