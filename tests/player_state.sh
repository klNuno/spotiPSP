#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT \
  -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/support \
  -Ivendor/nanopb -Ivendor/cJSON \
  tests/player_state.cpp vendor/cspot/src/PlayerState.cpp vendor/cspot/src/TrackReference.cpp \
  vendor/cspot/src/TimeProvider.cpp vendor/cspot/src/Utils.cpp vendor/cspot/src/ConfigJSON.cpp \
  vendor/cspot/support/Log.cpp \
  vendor/cspot/generated/protobuf/spirc.pb.c vendor/nanopb/pb_common.c \
  vendor/nanopb/pb_decode.c vendor/nanopb/pb_encode.c \
  -o build/native/player_state
build/native/player_state "$@"
