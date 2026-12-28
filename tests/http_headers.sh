#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 ${SANITIZE:--fsanitize=address,undefined -fno-sanitize-recover=all} -Iinclude tests/http_headers.cpp -o build/native/http_headers
build/native/http_headers
