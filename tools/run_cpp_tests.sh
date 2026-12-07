#!/usr/bin/env bash
# Builds and runs the host-side C++ unit tests for pure DS2 app code (no SDK needed).
# Usage (from the repo root, in WSL or any POSIX shell with g++ 13+): bash tools/run_cpp_tests.sh
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build-temp
g++ -std=c++23 -Wall -Wextra -Werror -I src/app -I tests/cpp tests/cpp/*.cpp -o build-temp/cpp_tests
build-temp/cpp_tests
