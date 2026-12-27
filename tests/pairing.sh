#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
  -ffunction-sections -fdata-sections -Wl,--gc-sections,--wrap=sendto -include cstdint \
  -DBELL_USE_MBEDTLS -DPB_ENABLE_MALLOC -DPB_FIELD_32BIT -DUSE_DEFAULT_STDLIB=1 \
  -Iinclude -Ivendor/cspot/include -Ivendor/cspot/generated -Ivendor/cspot/bell/include \
  -Ivendor/cspot/bell/nanopb -Ivendor/cspot/bell/cJSON \
  tests/pairing.cpp src/Pairing.cpp src/PairingProtocol.cpp vendor/cspot/src/LoginBlob.cpp \
  vendor/cspot/bell/src/CryptoMBedTLS.cpp vendor/cspot/bell/cJSON/cJSON.c \
  ${MBEDTLS_CFLAGS:-} ${MBEDTLS_LIBS:--lmbedcrypto} -o build/native/pairing
python3 tests/pairing.py build/native/pairing
