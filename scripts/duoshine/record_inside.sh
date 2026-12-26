#!/bin/bash
# What record_traffic.sh does inside the pretend gaming PC. One word at a time.
set -uo pipefail
export HOME=/tmp/deck XDG_RUNTIME_DIR=/tmp/run DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/run/bus
at=$HOME/.local/share/duoshine config=$HOME/.config/duoshine
stay() { local log=$1; shift; setsid "$@" >"/tmp/$log.log" 2>&1 </dev/null & }
case $1 in
record)
	mkdir -p $XDG_RUNTIME_DIR "$HOME/.local/share" "$config/sunshine"; chmod 700 $XDG_RUNTIME_DIR
	stay tcpdump tcpdump -i any -nn -s 2000 -B 65536 --immediate-mode -w /tmp/packets.pcap
	stay owners bash -c 'while :; do ss -tunapOH; sleep 0.3; done | awk "{line = \$1 \" \" \$5 \" \" \$6 \" \" \$7} !seen[line]++ {print line; fflush()}"'; sleep 2 ;;
part) printf '%s\t%s\n' "$(date +%s.%3N)" "$2" >>/tmp/parts; echo "PART $2" ;;
gaming-mode) # as in try_gamescope.sh, with SteamOS's name service beside it
	mkdir -p /run/dbus; dbus-daemon --system --fork; stay avahi avahi-daemon; stay bus dbus-daemon --session --address=$DBUS_SESSION_BUS_ADDRESS --nofork; sleep 1
	stay pipewire pipewire; sleep 1; stay wireplumber wireplumber; stay pulse pipewire-pulse; sleep 2
	SEATD_VTBOUND=0 stay seatd seatd; sleep 1
	DUOSHINE_INPUT=1 WLR_LIBINPUT_NO_DEVICES=1 LIBSEAT_BACKEND=seatd stay gamescope /w/trial/gamescope --backend headless -W 3840 -H 2160 -w 1920 -h 1080 -r 60 --xwayland-count 2 -- \
		bash -c 'env | grep DISPLAY >/tmp/gs-env; exec sleep 5000'
	sleep 6
	DISPLAY=:1 SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy stay game ffplay -loglevel error -fs -an -f lavfi -i testsrc2=size=1336x940:rate=60
	sleep 2 ;;
start) # with the settings the installer writes, except for the encoder, as there is no graphics card
	cp -r /w/trial/package "$at"; for word in link login; do bash "$at/bin/duoshine" $word; done
	printf '%s\n' 'sunshine_name = gaming-pc' 'capture = gamescope' 'upnp = disabled' 'origin_web_ui_allowed = pc' 'encoder = software' 'hevc_mode = 2' >"$config/sunshine.conf"
	cd "$at" || exit 1
	export CONFIGURATION_DIRECTORY=$config LD_LIBRARY_PATH=$at/lib DISPLAY=$(sed -n 's/^DISPLAY=//p' /tmp/gs-env | head -1)
	stay sunshine bin/sunshine "$config/sunshine.conf" "credentials_file=$XDG_RUNTIME_DIR/duoshine/sunshine.json"
	for _ in {1..80}; do grep -q "Configuration UI available" /tmp/sunshine.log && break; sleep 0.5; done
	pgrep -f bin/sunshine >/dev/null || { echo "DuoShine doesn't run:"; tail -20 /tmp/sunshine.log | cut -c1-200; } ;;
pair) bash "$at/bin/duoshine" pair "$2" </dev/null ;;
web) curl -fsS -m 20 -o /dev/null -w 'the web page answered with %{http_code}\n' https://example.com/; sleep 2 ;;
finish)
	pkill -INT tcpdump; sleep 2; pkill -f 'ss -tunapOH'
	tcpdump -nn -tt -r /tmp/packets.pcap >/out/packets 2>/dev/null
	# An encrypted connection says in its first message, readably, which name it wants. This keeps the addresses asked for the versions and their signatures.
	tcpdump -nn -tt -A -r /tmp/packets.pcap 'tcp dst port 443' 2>/dev/null | grep -a . |
		awk '/^[0-9]+\.[0-9]+ .* > [^ ]+\.443: /{split($0, a, " > "); sub(/\.443: .*/, "", a[2]); to = a[2]} /^github\.com|api\.github\.com|release-assets\.githubusercontent\.com/{print to}' | sort -u >/out/versions
	cp /tmp/parts /tmp/tcpdump.log /tmp/owners.log /out/
	grep -aiE 'error|fatal|avahi|CLIENT' /tmp/sunshine.log | cut -c1-160 | tail -15; pgrep -af sunshine | head -2 ;;
esac
