#!/bin/bash
# Whom does DuoShine talk to? A pretend gaming PC and a pretend device, each in a container of its own on a network with a way
# out to the internet. Everything the PC sends and receives is recorded: before DuoShine starts, five idle minutes, pairing,
# playing and folding, and afterwards. Nothing else lives in that container, so whatever goes out is DuoShine's or its
# Gamescope's, or one of the few programs named in the answer. The idle minutes hold DuoShine's daily look for a new version.   record_traffic.sh PACKAGE.tar.gz PROBE GAMESCOPE OUT
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(realpath -m "$4"); mkdir -p "$out" trial/package
tar -xzf "$1" -C trial/package; cp "$2" trial/probe; cp "$3" trial/gamescope; chmod +x trial/probe trial/gamescope
docker run --name prepared archlinux:latest pacman -Syu --noconfirm --needed gamescope pipewire pipewire-pulse wireplumber dbus avahi vulkan-swrast mesa \
	seatd xorg-xwayland python ffmpeg curl opus expat openssl inetutils which procps-ng iproute2 tcpdump >/dev/null 2>&1
docker commit prepared duoshine-traffic >/dev/null
docker network create duo >/dev/null
docker run -d --name pc --hostname gaming-pc --network duo --privileged -v "$PWD:/w:ro" -v "$out:/out" duoshine-traffic sleep infinity >/dev/null
docker run -d --name device --hostname device --network duo -v "$PWD:/w:ro" -e DUO_PROBE=/tmp/probe duoshine-traffic sleep infinity >/dev/null
address() { docker inspect -f '{{.NetworkSettings.Networks.duo.IPAddress}}' "$1"; }
printf 'pc %s\ndevice %s\n' "$(address pc)" "$(address device)" >"$out/addresses"
in_pc() { docker exec pc bash /w/scripts/duoshine/record_inside.sh "$@"; }
probe() { timeout 200 docker exec device /w/trial/probe "$@"; }

in_pc record
in_pc part "before DuoShine"; in_pc gaming-mode; sleep 30
in_pc part "DuoShine starts"; in_pc start; sleep 15
in_pc part "five idle minutes"; sleep 300
in_pc part "pairing"; (probe pair "$(address pc)" 1234 & sleep 3; in_pc pair 1234; wait) | tee "$out/pairing"; sleep 5
in_pc part "playing"
probe play "$(address pc)" game=Desktop codec=hevc speed=60 screen=1336x940 megabits=20 seconds=20 change=sharpness:75 | tee "$out/playing"
in_pc part "folding"
probe play "$(address pc)" game=Desktop codec=hevc speed=60 screen=1336x940 megabits=20 seconds=3 folds=10 | tail -8 | tee "$out/folding"
in_pc part "afterwards"; sleep 45
in_pc part "a web page, to prove the recorder"; in_pc web
in_pc part "end"; in_pc finish
sudo chmod -R a+rX "$out"
answer=0; python3 -I scripts/duoshine/read_traffic.py "$out" || answer=$?
grep -qx paired "$out/pairing" && grep -q "new picture after" "$out/playing" && grep -q "10 folds, 0 without" "$out/folding" || { echo "::error::DuoShine wasn't used the way it should have been, so the recording proves nothing"; exit 1; }
exit $answer
