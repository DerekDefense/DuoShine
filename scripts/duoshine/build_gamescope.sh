#!/bin/bash
# Builds Gamescope with DuoShine's patch, in an Arch container set back to a date before SteamOS's own base, so that it runs
# there.   build_gamescope.sh OUT_FOLDER
set -euo pipefail
here=$(cd "$(dirname "$0")/../.." && pwd); out=$(realpath -m "$1"); mkdir -p "$out"
git clone -q https://github.com/ValveSoftware/gamescope "$out/source"; cd "$out/source"
git checkout -q 7b1e43e0d713808195b561b1544a9c37ad6ad2a0; git submodule update --init -q --recursive
git apply "$here/steamos/gamescope/own-screen.patch"
meson setup build --buildtype=release -Dpipewire=enabled -Dinput_emulation=auto -Ddrm_backend=auto -Dsdl2_backend=disabled -Denable_openvr_support=false \
	-Denable_tests=false -Dbenchmark=disabled -Davif_screenshots=auto --force-fallback-for=wlroots,libliftoff,vkroots,libdisplay-info
ninja -C build
mkdir -p "$out/gamescope/path"
cp build/src/gamescope "$out/gamescope/"; strip "$out/gamescope/gamescope"; [[ ! -f build/src/gamescopectl ]] || cp build/src/gamescopectl "$out/gamescope/"
cp "$here/steamos/gamescope/gamescope-on-own-screen" "$out/gamescope/path/gamescope"; chmod +x "$out/gamescope/path/gamescope"
cp LICENSE "$out/gamescope/LICENSE"
ldd "$out/gamescope/gamescope" | awk '{print $1}' | sort | tr '\n' ' '

tar -czf "$out/duoshine-gamescope.tar.gz" -C "$out" gamescope; (cd "$out" && sha256sum duoshine-gamescope.tar.gz >duoshine-gamescope.tar.gz.sha256)

# The same again, but content with a software graphics driver, for try_gamescope.sh on a PC without a graphics card.
python3 - <<'PY'
p = "src/rendervulkan.cpp"; s = open(p).read()
old = '''support VK_EXT_physical_device_drm" );
		return false;'''
assert old in s, "Gamescope changed here"
open(p, "w").write(s.replace(old, old.rsplit("\n", 1)[0], 1))
PY
ninja -C build src/gamescope; mkdir -p "$out/test"; cp build/src/gamescope "$out/test/"
