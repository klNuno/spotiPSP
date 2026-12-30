#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -ffunction-sections -fdata-sections -Wl,--gc-sections,--wrap=sendto -include cstdint \
  -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT \
  -Iinclude -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/support \
  -Ivendor/nanopb -Ivendor/cJSON \
  tests/pairing.cpp src/Pairing.cpp src/PairingProtocol.cpp vendor/cspot/src/LoginBlob.cpp \
  vendor/cspot/support/Crypto.cpp vendor/cJSON/cJSON.c \
  ${MBEDTLS_CFLAGS:-} ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/pairing
python3 tests/pairing.py build/native/pairing
