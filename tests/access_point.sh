#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT \
  -DPLAINCONNECTION_H -DSHANNONCONNECTION_H -include tests/fake_access_point.h \
  -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/support \
  -Ivendor/nanopb -Ivendor/cJSON ${MBEDTLS_CFLAGS:-} \
  tests/access_point.cpp vendor/cspot/src/Session.cpp vendor/cspot/src/ApResolve.cpp vendor/cspot/src/LoginBlob.cpp \
  vendor/cspot/src/Packet.cpp vendor/cspot/src/Utils.cpp vendor/cspot/src/ConfigJSON.cpp vendor/cspot/support/JSONObject.cpp \
  vendor/cspot/support/Crypto.cpp vendor/cspot/support/Log.cpp \
  vendor/cJSON/cJSON.c vendor/cspot/generated/protobuf/authentication.pb.c vendor/cspot/generated/protobuf/keyexchange.pb.c \
  vendor/nanopb/pb_common.c vendor/nanopb/pb_decode.c vendor/nanopb/pb_encode.c \
  ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/access_point
build/native/access_point
