#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -pthread -DDNS_PORT=15353 -include cstdint \
  -Itests/socket-stubs -Iinclude tests/dns.cpp src/Dns.cpp -o build/native/dns
build/native/dns
