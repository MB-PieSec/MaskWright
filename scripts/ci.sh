#!/bin/sh
# CI-style local check: Debug build (ASan + UBSan), then the test suite.
set -eu
cd "$(dirname "$0")/.."

cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
