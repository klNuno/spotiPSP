#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -pthread -DCONNECT_TRY_MS=200 -DFIRMWARE_NAME_MS=300 -include cstdint \
  -Itests/socket-stubs -Iinclude -Ivendor/cspot/include tests/sockets.cpp src/Sockets.cpp src/Dns.cpp \
  -Wl,--wrap=select,--wrap=gethostbyname,--wrap=connect -o build/native/sockets
build/native/sockets
