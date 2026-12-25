#!/bin/bash
# Temporary: ordinary starts, as 1.0.0 did them and as they are now. Inside the container of record_traffic.sh
set -uo pipefail
export HOME=/tmp/deck XDG_RUNTIME_DIR=/tmp/run DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/run/bus
at=$HOME/.local/share/duoshine config=$HOME/.config/duoshine
mkdir -p $XDG_RUNTIME_DIR "$HOME/.local/share" "$config/sunshine"; chmod 700 $XDG_RUNTIME_DIR
bash /w/scripts/duoshine/record_inside.sh gaming-mode
cp -r /w/trial/package "$at"; bash "$at/bin/duoshine" link; cd "$at"
export DISPLAY=$(sed -n 's/^DISPLAY=//p' /tmp/gs-env | head -1) CONFIGURATION_DIRECTORY=$config; ulimit -c unlimited
shine() { LD_LIBRARY_PATH=$at/lib exec bin/sunshine "$config/sunshine.conf" "$@"; }
declare -A ends=([old]=0 [new]=0)
for i in $(seq "${1:-40}"); do for way in old new; do
	rm -rf "$config"; mkdir -p "$config/sunshine"; words=()
	printf '%s\n' 'sunshine_name = gaming-pc' 'capture = gamescope' 'upnp = disabled' 'origin_web_ui_allowed = pc' 'encoder = software' 'hevc_mode = 2' >"$config/sunshine.conf"
	if [[ $way == old ]]; then (shine --creds trial trial) >/dev/null 2>&1; else bash bin/duoshine login; words=("credentials_file=$XDG_RUNTIME_DIR/duoshine/sunshine.json"); fi
	(shine "${words[@]}") >/tmp/shine.log 2>&1 & p=$!
	for _ in {1..80}; do grep -q "Configuration UI available" /tmp/shine.log && break; kill -0 $p 2>/dev/null || break; sleep 0.25; done; sleep 1.5
	if kill -0 $p 2>/dev/null; then kill $p; wait $p 2>/dev/null; else
		wait $p; code=$?; ends[$way]=$((ends[$way] + 1)); echo "!! start $i, $way: ended with $code"; tail -4 /tmp/shine.log | cut -c1-200
		for core in /tmp/core.*; do [[ -e $core ]] && LD_LIBRARY_PATH=$at/lib gdb -batch -ex bt -ex "info threads" bin/sunshine "$core" 2>/dev/null | grep -E "^#|^\*|Thread" | cut -c1-200 | head -40; rm -f "$core"; done
	fi
done; done
pgrep gamescope >/dev/null && echo "Gamescope is still there"
echo "MEASURED: ${1:-40} starts each. Ended by itself: old way ${ends[old]}, new way ${ends[new]}"
