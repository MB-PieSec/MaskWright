#!/bin/sh
# Fuzz the IPC framing parser. Needs clang: sudo apt install -y clang
set -eu
cd "$(dirname "$0")/.."

cmake -S . -B build-fuzz -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_C_COMPILER=clang -DMW_BUILD_FUZZER=ON
cmake --build build-fuzz -j
# First dir is where libFuzzer writes new units; keep the tree clean.
mkdir -p build-fuzz/corpus-ipc build-fuzz/corpus-json
./build-fuzz/tests/fuzz_ipc_recv build-fuzz/corpus-ipc tests/fuzz/corpus/ipc "$@"
./build-fuzz/tests/fuzz_json build-fuzz/corpus-json tests/fuzz/corpus/json "$@"
