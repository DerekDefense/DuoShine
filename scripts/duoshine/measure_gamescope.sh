#!/bin/bash
# How often does a Gamescope end when a capture changes its size? Prints the count and never fails.
#   measure_gamescope.sh GAMESCOPE ROUNDS PAUSE_MS [BUSY_PROGRAMS]     inside the container of try_in_docker.sh
set -uo pipefail
gamescope=$(realpath "$1") rounds=$2 pause=$3 busy=${4:-0}
export HOME=/tmp/deck XDG_RUNTIME_DIR=/tmp/run-measure; mkdir -p $HOME $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
eval "$(dbus-launch --sh-syntax)"
pipewire >/dev/null 2>&1 & pw=$!; sleep 1; wireplumber >/dev/null 2>&1 & wp=$!; sleep 1
[[ -x /tmp/stress ]] || gcc -O1 -w scripts/duoshine/gamescope_stress.c -o /tmp/stress $(pkg-config --cflags --libs libpipewire-0.3)
loads=(); for ((i = 0; i < busy; i++)); do (while :; do :; done) & loads+=($!); done
ends=0 done=0
while ((done < rounds)); do
	"$gamescope" --backend headless -W 3840 -H 2160 -w 1920 -h 1080 -r 60 --xwayland-count 2 -- bash -c 'echo $DISPLAY >/tmp/measure-display; exec sleep 3000' >/tmp/measure.log 2>&1 & g=$!
	sleep 6
	DISPLAY=:$(($(tr -d : </tmp/measure-display) + 1)) SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy ffplay -loglevel error -fs -an -f lavfi -i testsrc2=size=1336x940:rate=60 >/dev/null 2>&1 & game=$!
	sleep 3
	node=$(pw-dump | python3 -c 'import json, sys; [print(n["info"]["props"]["object.serial"]) for n in json.load(sys.stdin) if (n.get("info") or {}).get("props", {}).get("node.name") == "gamescope"]' | head -1)
	timeout 400 /tmp/stress "$node" $((rounds - done)) "$pause" >/tmp/stress.out 2>&1
	went=$(grep -oE '[0-9]+' /tmp/stress.out | tail -1); done=$((done + ${went:-0} + 1))
	if kill -0 $g 2>/dev/null; then kill $g $game 2>/dev/null; wait $g 2>/dev/null; [[ -s /tmp/stress.out ]] || break
	else ends=$((ends + 1)); grep -aE 'Assert|out of buffers' /tmp/measure.log | tail -2; kill $game 2>/dev/null; fi
done
kill $wp $pw "${loads[@]}" 2>/dev/null
echo "MEASURED: ended $ends times in $((done > rounds ? rounds : done)) captures of changing size (paused $pause ms before letting go, $busy busy programs beside it)"
exit 0
