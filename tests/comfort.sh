#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -g -O1 -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -Iinclude tests/comfort.cpp -o build/native/comfort
build/native/comfort
