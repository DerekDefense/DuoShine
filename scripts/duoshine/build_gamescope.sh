#!/bin/bash
# Builds Gamescope with DuoShine's patch, in an Arch container set back to a date before SteamOS's own base, so that it runs
# there.   build_gamescope.sh OUT_FOLDER
set -euo pipefail
here=$(cd "$(dirname "$0")/../.." && pwd); out=$(realpath -m "$1"); mkdir -p "$out"
git clone -q https://github.com/ValveSoftware/gamescope "$out/source"; cd "$out/source"
git checkout -q 7b1e43e0d713808195b561b1544a9c37ad6ad2a0; git submodule update --init -q --recursive
git apply "$here/steamos/gamescope/own-screen.patch"
meson setup build --buildtype=release -Dpipewire=enabled -Dinput_emulation=auto -Ddrm_backend=auto -Dsdl2_backend=disabled -Denable_openvr_support=false -Denable_gamescope_wsi_layer=false \
	-Denable_tests=false -Dbenchmark=disabled -Davif_screenshots=auto --force-fallback-for=wlroots,libliftoff,vkroots,libdisplay-info
ninja -C build
mkdir -p "$out/gamescope/path"
cp build/src/gamescope "$out/gamescope/"; strip "$out/gamescope/gamescope"; [[ ! -f build/src/gamescopectl ]] || cp build/src/gamescopectl "$out/gamescope/"
cp "$here/steamos/gamescope/gamescope-on-own-screen" "$out/gamescope/path/gamescope"; chmod +x "$out/gamescope/path/gamescope"
cp LICENSE "$out/gamescope/LICENSE"
ldd "$out/gamescope/gamescope" | awk '{print $1}' | sort | tr '\n' ' '

tar -czf "$out/duoshine-gamescope.tar.gz" -C "$out" gamescope; (cd "$out" && sha256sum duoshine-gamescope.tar.gz >duoshine-gamescope.tar.gz.sha256)

# The same again for try_gamescope.sh on a PC without a graphics card, where no memory can be shared by the card and nothing
# says when a picture is ready.
python3 - <<'PY'
def change(p, old, new):
    s = open(p).read(); assert old in s, f"Gamescope changed in {p}"; open(p, "w").write(s.replace(old, new, 1))
change("src/rendervulkan.cpp", "\tif ( flags.bFlippable == true )", "\tflags.bFlippable = flags.bExportable = false;\n\tif ( flags.bFlippable == true )")
change("src/steamcompmgr.cpp", "\t\t\tfence = newCommit->vulkanTex->memoryFence();", "\t\t\tfence = newCommit->vulkanTex->memoryFence();\n\t\t\tif ( fence < 0 ) fence = eventfd( 1, EFD_CLOEXEC );")
change("src/steamcompmgr.cpp", "#include", "#include <sys/eventfd.h>\n#include")
PY
ninja -C build src/gamescope; mkdir -p "$out/test" "$out/ordinary"; cp build/src/gamescope "$out/test/"

# And once more without DuoShine's lock, as SteamOS's own is, to measure what that means.
python3 - <<'PY'
p = "src/pipewire.cpp"; s = open(p).read()
for gone in ("\tstd::scoped_lock lock{ s_BufferMutex };\n", "\tif (!buffer)\n\t\treturn; // taken away a moment ago\n", "\tpw_buffer->user_data = nullptr;\n\tif (!buffer)\n\t\treturn;\n"):
    assert gone in s, "the lock has changed"; s = s.replace(gone, "")
open(p, "w").write(s)
PY
ninja -C build src/gamescope; cp build/src/gamescope "$out/ordinary/"
