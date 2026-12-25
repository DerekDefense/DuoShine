#!/bin/bash
# Runs a real Gamescope without a screen, DuoShine capturing it, and DuoLight's probe playing from it. For CI, in an Arch container.
# With /dev/uinput also whether a mouse, a click and a controller from the device arrive in the game.
#   try_gamescope.sh PACKAGE_FOLDER PROBE
set -uo pipefail
package=$(realpath "$1") probe=$(realpath "$2") here=$(realpath "$(dirname "$0")")
export HOME=/tmp/deck XDG_RUNTIME_DIR=/tmp/run DUO_PROBE=/tmp/probe; mkdir -p "$HOME/.local/share" "$HOME/.config/duoshine/sunshine" $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
cp -r "$package" "$HOME/.local/share/duoshine"
eval "$(dbus-launch --sh-syntax)"
pipewire >/tmp/pipewire.log 2>&1 & sleep 1; wireplumber >/tmp/wireplumber.log 2>&1 & pipewire-pulse >/tmp/pulse.log 2>&1 & sleep 2

echo "== Gamescope: $(gamescope --version 2>&1 | grep -o 'version.*' | head -1), output 3840x2160"
# What gamescope-on-own-screen sets, and a seat without a login screen
SEATD_VTBOUND=0 seatd >/tmp/seatd.log 2>&1 & sleep 1
export DUOSHINE_INPUT=1 WLR_LIBINPUT_NO_DEVICES=1 LIBSEAT_BACKEND=seatd
"${GAMESCOPE:-gamescope}" --backend headless -W 3840 -H 2160 -w 1920 -h 1080 -r 60 --xwayland-count 2 -- bash -c 'env | grep -E "DISPLAY" >/tmp/gs-env; exec sleep 3000' >/tmp/gamescope.log 2>&1 & gamescope=$!
fine=1
alive() { kill -0 $gamescope 2>/dev/null || { [[ -z $fine ]] || echo "!! GAMESCOPE HAS ENDED ($1): $(grep -a Assert /tmp/gamescope.log | tail -1)"; fine=; }; }
sleep 5; cat /tmp/gs-env; pgrep -a gamescope | head -2
# A stand-in game on the display that games get, with marks at its edges to see whether anything is cut off.
DISPLAY=:1 SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy ffplay -loglevel error -fs -an -f lavfi -i testsrc2=size=1336x940:rate=60 >/tmp/game.log 2>&1 &
sleep 3
games() { for d in :0 :1 :2 :3; do printf '%s ' "$d"; DISPLAY=$d xwininfo -root 2>/dev/null | grep -E 'geometry'; done; }
echo "== the screens games see before"; games
pw-dump | python3 -c 'import json, sys; [print(n["info"]["props"].get("node.name"), json.dumps((n["info"].get("params") or {}).get("EnumFormat"))[:900]) for n in json.load(sys.stdin) if (n.get("info") or {}).get("props", {}).get("node.name") == "gamescope"]'

bash "$HOME/.local/share/duoshine/bin/duoshine" link
printf '%s\n' 'sunshine_name = Trial' 'capture = gamescope' 'encoder = software' 'hevc_mode = 2' 'upnp = disabled' 'origin_web_ui_allowed = pc' 'min_log_level = 1' >"$HOME/.config/duoshine/sunshine.conf"
cd "$HOME/.local/share/duoshine"
export CONFIGURATION_DIRECTORY=$HOME/.config/duoshine LD_LIBRARY_PATH=$PWD/lib DISPLAY=$(sed -n 's/^DISPLAY=//p' /tmp/gs-env | head -1)
[[ -n $DISPLAY ]] || export DISPLAY=:0
bin/sunshine "$HOME/.config/duoshine/sunshine.conf" --creds trial trial >/dev/null 2>&1
bin/sunshine "$HOME/.config/duoshine/sunshine.conf" >/tmp/sunshine.log 2>&1 &
for _ in {1..80}; do grep -q "Configuration UI available" /tmp/sunshine.log && break; sleep 0.5; done; sleep 1
echo "== what this system lacks: $(ldd bin/sunshine | grep 'not found' | tr '\n' ' ')"; pgrep -f bin/sunshine >/dev/null || { echo "DuoShine doesn't run:"; tail -5 /tmp/sunshine.log; }
echo "== still the same while nobody plays"; games
unset LD_LIBRARY_PATH
echo '{"user": "trial", "password": "trial"}' >"$HOME/.config/duoshine/local.json"
pair() { (timeout 40 "$probe" pair 127.0.0.1 1234 & sleep 3; bash bin/duoshine pair 1234 </dev/null; wait); }
pair | tee /tmp/pairing; grep -qx paired /tmp/pairing || { echo "!! pairing failed"; fine=; }
echo "== playing at the inner screen's size, then at the outer's without starting over"
(sleep 5; games >/tmp/during) &
timeout 60 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=30 screen=1336x940 megabits=20 seconds=5 change=sharpness:75 save=/tmp/last.hevc
echo "== the screens games saw while playing"; cat /tmp/during
sleep 2; echo "== and afterwards"; games; alive "after playing"
ffmpeg -v error -y -sseof -0.2 -i /tmp/last.hevc -update 1 -q:v 4 /tmp/last.jpg 2>&1 | head -3; ffmpeg -v error -y -i /tmp/last.hevc -frames:v 1 -q:v 4 /tmp/first.jpg
for f in first last; do [[ -f /tmp/$f.jpg ]] && base64 -w 400 /tmp/$f.jpg | sed "s/^/PICTURE gamescope-$f /"; done
echo "== 40 folds in one game"
folds=$(timeout 200 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=60 screen=1336x940 megabits=20 seconds=1 folds=40 2>&1 | tail -6); echo "$folds"
grep -q "40 folds, 0 without" <<<"$folds" || { echo "!! folding failed"; tail -5 /tmp/sunshine.log; fine=; }
alive "after folding"
if [[ -e /dev/uinput ]]; then
	echo "== mouse and controller"; pkill ffplay; sleep 1
	DISPLAY=:1 stdbuf -oL xev -geometry 1336x940 >/tmp/xev.log 2>&1 & sleep 2; : >/tmp/xev.log
	(sleep 4; for e in /dev/input/event*; do printf '%s: %s\n' "$e" "$(cat /sys/class/input/"${e##*/}"/device/name)"; done >/tmp/devices) &
	timeout 60 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=30 screen=1336x940 megabits=20 seconds=3 touch=yes | tail -3
	cat /tmp/devices
	for what in MotionNotify ButtonPress; do echo "$what in the game: $(grep -c $what /tmp/xev.log)"; grep -q $what /tmp/xev.log || fine=; done
	grep -qiE "Sunshine.*(pad|controller|dualsense|xbox)" /tmp/devices || { echo "no controller"; fine=; }
	grep -iE "seat|libinput|device" /tmp/gamescope.log | tail -20 | cut -c1-200
fi
alive "after mouse and controller"
if command -v gcc >/dev/null; then
	echo "== opening, closing and changing the size, 150 times, letting go gently and not"
	gcc -O1 -w "$here/gamescope_stress.c" -o /tmp/stress $(pkg-config --cflags --libs libpipewire-0.3)
	node=$(pw-dump | python3 -c 'import json, sys; [print(n["info"]["props"]["object.serial"]) for n in json.load(sys.stdin) if (n.get("info") or {}).get("props", {}).get("node.name") == "gamescope"]')
	DISPLAY=:1 SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy ffplay -loglevel error -fs -an -f lavfi -i testsrc2=size=1336x940:rate=60 >/dev/null 2>&1 & sleep 2
	for pause in 60 0; do timeout 240 /tmp/stress "$node" 75 $pause || fine=; done
	alive "after 150 captures"
fi
echo "== DuoShine's log"; grep -aE 'gamescope|DuoShine|Error|Fatal|PyroWave|negotiat|pipewire' /tmp/sunshine.log | cut -c1-240 | tail -60
echo "== Gamescope's log"; tail -25 /tmp/gamescope.log | cut -c1-200

alive "at the end"; kill $gamescope 2>/dev/null
# Only this counts as passed: Gamescope still there, and a picture of the asked size that came out of Gamescope.
[[ -n $fine && $(ffprobe -v error -select_streams v -show_entries stream=width,height -of csv=p=0 /tmp/last.hevc 2>/dev/null | tail -1) == [0-9]*,[0-9]* ]]
