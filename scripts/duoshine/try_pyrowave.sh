#!/bin/bash
# Encodes with PyroWave as a 10-bit stream does at its start, a blank picture from memory and then a shared one, and decodes the result.
#   try_pyrowave.sh FOLDER   with libpyrowave-shared.so.1. Needs a graphics card or a software driver that can do it: Mesa 25.2 can.
set -euo pipefail
library=$(cd "$1" && pwd)
source=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
headers=$source/third-party/build-deps/third-party/FFmpeg/Vulkan-Headers/include # the system's may be too old for PyroWave's
g++ -std=c++17 -O2 -I"$headers" -I"$source" "$source/scripts/duoshine/try_pyrowave.cpp" -o "$work/try_pyrowave" -lvulkan -ldl
LD_LIBRARY_PATH=$library LP_NATIVE_VECTOR_WIDTH=512 "$work/try_pyrowave"
