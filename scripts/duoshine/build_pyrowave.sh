#!/bin/bash
# Builds PyroWave's library at the version whose header is in third-party/pyrowave.   build_pyrowave.sh FOLDER
set -euo pipefail
commit=a32b05e03d70826b19d4d11ff74fe166ed74371b
mkdir -p "$1"; cd "$1"
[[ -d pyrowave ]] || git clone -q https://github.com/Themaister/pyrowave
git -C pyrowave checkout -q $commit
(cd pyrowave && bash checkout_granite.sh)
flags=(-DCMAKE_BUILD_TYPE=Release)
[[ $(uname) != Linux ]] || flags+=(-DCMAKE_SHARED_LINKER_FLAGS="-static-libstdc++ -static-libgcc" -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc")
cmake -S pyrowave -B build -G Ninja "${flags[@]}"
cmake --build build --target pyrowave-shared
