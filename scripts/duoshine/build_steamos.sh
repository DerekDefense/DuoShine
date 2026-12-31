#!/bin/bash
# Builds DuoShine's package for SteamOS on Ubuntu 24.04, whose C library is older than SteamOS's.   build_steamos.sh OUT [GAMESCOPE.tar.gz]
# With the second, from build_gamescope.sh, DuoShine's own Gamescope goes into the package. DUOSHINE_VERSION is the number of
# a release; everything else calls itself a test build. Needs what .github/workflows/steamos.yml installs.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(realpath -m "$1") gamescope=${2:+$(realpath "$2")}; mkdir -p "$out"
export CC=${CC:-gcc-14} CXX=${CXX:-g++-14}

# So that a release also calls itself by its number, to DuoLight, in the panel and in the settings page.
[[ -z ${DUOSHINE_VERSION:-} ]] || export BRANCH=release BUILD_VERSION=$DUOSHINE_VERSION COMMIT=$(git rev-parse HEAD)
cmake -S . -B build-steamos -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/duoshine -DSUNSHINE_ASSETS_DIR=share/sunshine -DSUNSHINE_ASSETS_DIR_DEF=share/sunshine \
	-DBUILD_DOCS=OFF -DBUILD_TESTS=OFF -DBUILD_WERROR=OFF -DSUNSHINE_ENABLE_CUDA=OFF -DSUNSHINE_ENABLE_TRAY=OFF ${CMAKE_ARGS:-}
cmake --build build-steamos
[[ -f $out/work/build/libpyrowave-shared.so.1 ]] || scripts/duoshine/build_pyrowave.sh "$out/work"

p=$out/package; mkdir -p "$p"/{bin,spare,share}
cp build-steamos/sunshine "$p/bin/"; strip "$p/bin/sunshine"; patchelf --remove-rpath "$p/bin/sunshine"
echo "${DUOSHINE_VERSION:-test build $(git rev-parse --short=8 HEAD)}" >"$p/share/VERSION"
[[ -z $gamescope ]] || tar -xzf "$gamescope" -C "$p"
"$CXX" -std=c++20 -O2 -Wall -static-libstdc++ -static-libgcc steamos/pictures/pictures.cpp -o "$p/bin/duoshine-pictures" -lvulkan -lX11; strip "$p/bin/duoshine-pictures"
cp steamos/pictures/font.bin "$p/share/pictures-font.bin"; cp steamos/pictures/font-licence.txt "$p/share/LICENSE-font"
cp steamos/{duoshine,duoshine-announce,duoshine-games,duoshine-check,duoshine-extras,duoshine-filter,duoshine-screen,duoshine-pair,duoshine-update,duoshine-wake} "$p/bin/"
cp steamos/duoshine.{service,desktop,png} "$p/share/"
DESTDIR=$out/install cmake --install build-steamos >/dev/null
cp -r "$out/install/duoshine/share/sunshine" "$p/share/"
cp SUNSHINE.json LICENSE "$p/share/"; cp third-party/pyrowave/LICENSE "$p/share/LICENSE-pyrowave"
[[ ! -f decky/DuoShine-decky.zip ]] || cp decky/DuoShine-decky.zip "$p/share/"

# Everything it links to goes along, except the C library itself and what belongs to the graphics driver.
system='/(ld-linux[^/]*|(libc|libm|libmvec|libdl|librt|libpthread|libresolv|libgcc_s|libvulkan|libdrm[a-z_]*|libgbm|libEGL|libGL|libGLX|libGLdispatch|libwayland-[a-z]+)\.so[^/]*)$'
ldd build-steamos/sunshine | awk '$3 ~ /^\// {print $3}' | grep -vE "$system" | while read -r lib; do cp -L "$lib" "$p/spare/"; done
cp -L "$out/work/build/libpyrowave-shared.so.1" "$p/spare/"
# Whose they are, and on what terms.
mkdir -p "$p/share/libraries"
for file in "$p"/spare/*; do
	package=$(dpkg -S "$(basename "$(readlink -f "$(ldconfig -p | awk -v n="$(basename "$file")" '$1 == n {print $NF; exit}')")")" 2>/dev/null | head -1 | cut -d: -f1) || true
	[[ -n $package && -f /usr/share/doc/$package/copyright ]] || continue
	cp -L "/usr/share/doc/$package/copyright" "$p/share/libraries/$package.txt"
	dpkg-query -W -f '${Package} ${Version} (Ubuntu source package ${source:Package})\n' "$package"
done | sort -u >"$p/share/libraries/LIST.txt"
# None of them may be older than what Ubuntu offers, or known holes would go along.
old=$(apt list --upgradable 2>/dev/null | sed -n 's|/.*||p' | grep -xFf <(awk '{print $1}' "$p/share/libraries/LIST.txt") || true)
[[ -z $old || -n ${OLD_LIBRARIES_ARE_FINE:-} ]] || { echo "Ubuntu has updates for libraries that would go along:" $old; exit 1; }

# Whatever the program itself asks for must be there or be the system's own.
for name in $(readelf -d "$p/bin/sunshine" | sed -n 's/.*NEEDED.*\[\(.*\)\]/\1/p'); do
	[[ -e $p/spare/$name ]] || grep -qE "$system" <<<"/$name" || { echo "The package lacks $name"; exit 1; }
done
tar -czf "$out/duoshine-steamos.tar.gz" -C "$p" bin spare share $([[ -z $gamescope ]] || echo gamescope)
ls -la "$out"/*.tar.gz; ls "$p/spare" | tr '\n' ' '
