#!/bin/sh
set -eu
mkdir -p build/native
g++ -std=c++17 -O1 -pthread -Itests/worker-stubs -Iinclude \
  tests/net_worker.cpp src/NetWorker.cpp -o build/native/net_worker
build/native/net_worker
