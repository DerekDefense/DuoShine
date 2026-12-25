#!/bin/bash
# Temporary: one first start in a fresh container, exactly as record_traffic.sh does it.   starts_once.sh old|new
set -uo pipefail
way=$1; export HOME=/tmp/deck XDG_RUNTIME_DIR=/tmp/run DBUS_SESSION_BUS_ADDRESS=unix:path=/tmp/run/bus
at=$HOME/.local/share/duoshine config=$HOME/.config/duoshine; ulimit -c unlimited
inside() { bash /w/scripts/duoshine/record_inside.sh "$@"; }
inside record; inside gaming-mode; sleep 8
if [[ $way == new ]]; then inside start; else
	sed 's|for word in link login; do bash "$at/bin/duoshine" $word; done|bash "$at/bin/duoshine" link|; s|"credentials_file=[^"]*"||; s|^\tstay sunshine|\tbin/sunshine "$config/sunshine.conf" --creds trial trial >/dev/null 2>\&1; stay sunshine|' /w/scripts/duoshine/record_inside.sh >/tmp/old.sh
	bash /tmp/old.sh start; fi
sleep 3
if pgrep -f bin/sunshine >/dev/null; then echo "FINE $way"; else
	echo "!! ENDED $way"; tail -12 /tmp/sunshine.log | cut -c1-200
	for core in /tmp/core.*; do [[ -e $core ]] && LD_LIBRARY_PATH=$at/lib gdb -batch -ex bt -ex "thread apply all bt 8" "$at/bin/sunshine" "$core" 2>/dev/null | grep -E "^#|^Thread" | cut -c1-180 | head -90; done
fi
