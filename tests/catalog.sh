#!/bin/sh
set -eu
mkdir -p build/native
gcc -c -Ivendor/cspot/bell/cJSON vendor/cspot/bell/cJSON/cJSON.c -o build/native/cjson-catalog.o
g++ -std=c++17 -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude -Ivendor/cspot/bell/cJSON \
  tests/catalog.cpp src/Catalog.cpp src/Proto.cpp build/native/cjson-catalog.o -o build/native/catalog
build/native/catalog
