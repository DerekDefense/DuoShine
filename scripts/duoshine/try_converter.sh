#!/bin/bash
# Compiles try_converter.cpp, which says what it tries, with what a build of DuoShine has left behind.
#   try_converter.sh BUILD PROGRAM   BUILD is the folder that CMake used. PROGRAM then runs wherever /dev/udmabuf and a Vulkan driver are
set -euo pipefail
build=$(cd "$1" && pwd) out=$(realpath -m "$2")
cd "$(dirname "$0")/../.."
cmake --build "$build" --target vulkan_shaders >/dev/null
mapfile -t flags < <(python3 -I - "$build/compile_commands.json" <<'P'
import json, shlex, sys
words = shlex.split(next(c for c in json.load(open(sys.argv[1])) if c['file'].endswith('linux/vulkan_encode.cpp'))['command'])
print(*(w for i, w in enumerate(words) if w.startswith(('-I', '-D', '-std')) or '-isystem' in words[i - 1:i + 1]), sep='\n')
P
)
"${CXX:-g++}" -O2 -w "${flags[@]}" scripts/duoshine/try_converter.cpp -o "$out" -static-libstdc++ -static-libgcc \
	"$build/_deps/ffmpeg/lib/libavutil.a" -lvulkan -ldrm -lva -lva-drm -lva-x11 -lX11 -ldl
