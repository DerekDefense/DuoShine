#!/bin/bash
# Runs try_gamescope.sh on the newest Arch Linux, with this machine's own devices and network, so that a controller made in there is
# announced in there too. Needs uinput.   try_in_docker.sh PACKAGE.tar.gz PROBE GAMESCOPE
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p trial/package; tar -xzf "$1" -C trial/package; cp "$2" trial/probe; cp "$3" trial/gamescope; chmod +x trial/probe trial/gamescope
sudo modprobe uinput
# So that no outgoing connection of this machine happens to sit on one of DuoShine's ports
sudo sysctl -q -w net.ipv4.ip_local_reserved_ports=47984-48010
docker run --rm --privileged --network host -e TRIAL -v /dev:/dev -v /run/udev:/run/udev:ro -v "$PWD:/w" -w /w archlinux:latest bash -c '
	pacman -Syu --noconfirm --needed gamescope pipewire pipewire-pulse wireplumber dbus vulkan-swrast mesa mesa-utils seatd xorg-xwininfo xorg-xprop v4l-utils xorg-xwayland python ffmpeg curl opus expat openssl inetutils which procps-ng >/dev/null
	GAMESCOPE=$PWD/trial/gamescope bash scripts/duoshine/try_gamescope.sh trial/package trial/probe "${TRIAL:-}"'
