#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -pthread \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -include cstdint -include arpa/inet.h \
  -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT -DUSE_DEFAULT_STDLIB=1 \
  -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/bell/include \
  -Ivendor/cspot/bell/nanopb -Ivendor/cspot/bell/cJSON \
  tests/connection.cpp vendor/cspot/src/PlainConnection.cpp vendor/cspot/src/ShannonConnection.cpp \
  vendor/cspot/src/Shannon.cpp vendor/cspot/src/Packet.cpp vendor/cspot/src/Utils.cpp vendor/cspot/bell/src/BellLogger.cpp \
  -Wl,--wrap=send -o build/native/connection
build/native/connection
