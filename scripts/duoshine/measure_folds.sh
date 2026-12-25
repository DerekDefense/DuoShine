#!/bin/bash
# DuoShine itself, starting, folding and leaving over and over: how often does Gamescope end, and how often DuoShine?
# Prints the count and never fails. Inside an Arch container, like try_gamescope.sh.
#   measure_folds.sh PACKAGE_FOLDER PROBE GAMESCOPE GAMES FOLDS_IN_EACH
set -uo pipefail
package=$(realpath "$1") probe=$(realpath "$2") gamescope=$(realpath "$3") games=$4 folds=$5
t=$(mktemp -d); export HOME=$t/deck XDG_RUNTIME_DIR=$t/run DUO_PROBE=$t/probe
mkdir -p "$HOME/.local/share" "$HOME/.config/duoshine/sunshine" "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; cp -r "$package" "$HOME/.local/share/duoshine"
config=$HOME/.config/duoshine; at=$HOME/.local/share/duoshine
eval "$(dbus-launch --sh-syntax)"
pipewire >/dev/null 2>&1 & sleep 1; wireplumber >/dev/null 2>&1 & pipewire-pulse >/dev/null 2>&1 & sleep 1
bash "$at/bin/duoshine" link
printf '%s\n' 'sunshine_name = Trial' 'capture = gamescope' 'encoder = software' 'hevc_mode = 2' 'upnp = disabled' 'origin_web_ui_allowed = pc' 'min_log_level = 1' >"$config/sunshine.conf"
shine() { (cd "$at" && CONFIGURATION_DIRECTORY=$config LD_LIBRARY_PATH=$at/lib DISPLAY=$(<"$t/display") exec bin/sunshine "$config/sunshine.conf" "$@"); }

start_gamescope() {
	"$gamescope" --backend headless -W 3840 -H 2160 -w 1920 -h 1080 -r 60 --xwayland-count 2 -- bash -c "echo \$DISPLAY >$t/display; exec sleep 9000" >"$t/gamescope.log" 2>&1 & gs=$!
	sleep 6
	DISPLAY=:$(($(tr -d : <"$t/display") + 1)) SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy ffplay -loglevel error -fs -an -f lavfi -i testsrc2=size=1336x940:rate=60 >/dev/null 2>&1 & game=$!
	sleep 2
}
start_shine() {
	shine >"$t/shine.log" 2>&1 & ds=$!
	for _ in {1..80}; do grep -q "Configuration UI available" "$t/shine.log" && break; sleep 0.5; done; sleep 0.5
}
start_gamescope; shine --creds trial trial >/dev/null 2>&1; start_shine
(timeout 40 "$probe" pair 127.0.0.1 1234 & sleep 3; curl --noproxy '*' -sk -u trial:trial -H 'Content-Type: application/json' -d '{"pin":"1234","name":"probe"}' https://127.0.0.1:47990/api/pin >/dev/null; wait) | tail -1

gamescope_ends=0 shine_ends=0 done=0 captures=0
for ((i = 1; i <= games; i++)); do
	out=$(timeout 200 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=60 screen=1336x940 megabits=20 seconds=1 folds="$folds" 2>&1)
	done=$((done + $(grep -oE '^[0-9]+ folds, ' <<<"$out" | grep -oE '[0-9]+' || echo 0)))
	sleep 0.5
	if ! kill -0 $gs 2>/dev/null; then
		gamescope_ends=$((gamescope_ends + 1)); echo "game $i: Gamescope ended. $(grep -a Assert "$t/gamescope.log" | tail -1)"; grep -aE 'out of buffers|state changed' "$t/gamescope.log" | sed 's/\x1b\[[0-9;]*m//g' | tail -6
		captures=$((captures + $(grep -ac 'changed: streaming' "$t/gamescope.log")))
		kill $game $ds 2>/dev/null; wait $ds 2>/dev/null; start_gamescope; start_shine
	elif ! kill -0 $ds 2>/dev/null; then
		shine_ends=$((shine_ends + 1)); echo "game $i: DuoShine ended. $(tail -1 <<<"$out")"; start_shine
	fi
done
captures=$((captures + $(grep -ac 'changed: streaming' "$t/gamescope.log")))
echo "MEASURED: $games games, $done folds finished, $captures captures. Gamescope ended $gamescope_ends times, DuoShine $shine_ends times. Out of buffers in the last log: $(grep -ac 'out of buffers' "$t/gamescope.log")"
kill $ds $game $gs 2>/dev/null
exit 0
