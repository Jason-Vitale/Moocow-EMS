#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
cmake -B build-tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS="-fsanitize=thread -g"
cmake --build build-tsan -j
TSAN_OPTIONS="halt_on_error=1" ctest --test-dir build-tsan --output-on-failure