#!/usr/bin/env bash
# Build and run the host tests. No device needed; the tests only talk to 127.0.0.1.
set -euo pipefail
cd "$(dirname "$0")/../.."
cmake -S tests/host -B build/host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host -j
cmake -S tests/host -B build/host-tsan -DCMAKE_BUILD_TYPE=Debug -DE1001_TSAN=ON
cmake --build build/host-tsan -j
ctest --test-dir build/host --output-on-failure -j4
ctest --test-dir build/host-tsan --output-on-failure
