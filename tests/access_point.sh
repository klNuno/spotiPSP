#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT -DBELL_USE_MBEDTLS -DUSE_DEFAULT_STDLIB=1 \
  -DPLAINCONNECTION_H -DSHANNONCONNECTION_H -include tests/fake_access_point.h \
  -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/bell/include \
  -Ivendor/cspot/bell/nanopb -Ivendor/cspot/bell/cJSON ${MBEDTLS_CFLAGS:-} \
  tests/access_point.cpp vendor/cspot/src/Session.cpp vendor/cspot/src/ApResolve.cpp vendor/cspot/src/LoginBlob.cpp \
  vendor/cspot/src/Packet.cpp vendor/cspot/src/Utils.cpp vendor/cspot/src/ConfigJSON.cpp vendor/cspot/bell/src/JSONObject.cpp \
  vendor/cspot/bell/src/CryptoMBedTLS.cpp vendor/cspot/bell/src/BellLogger.cpp vendor/cspot/bell/src/NanoPBHelper.cpp \
  vendor/cspot/bell/cJSON/cJSON.c vendor/cspot/generated/protobuf/authentication.pb.c vendor/cspot/generated/protobuf/keyexchange.pb.c \
  vendor/cspot/bell/nanopb/pb_common.c vendor/cspot/bell/nanopb/pb_decode.c vendor/cspot/bell/nanopb/pb_encode.c \
  ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/access_point
build/native/access_point
