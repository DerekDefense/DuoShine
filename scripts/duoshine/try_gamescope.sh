#!/bin/bash
# Runs a real Gamescope without a screen, DuoShine capturing it, and DuoLight's probe playing from it. For CI, in an Arch container.
# With /dev/uinput also whether a controller from the device arrives.
#   try_gamescope.sh PACKAGE_FOLDER PROBE [folds|codecs|screen]   the last word runs only that part
set -uo pipefail
package=$(realpath "$1") probe=$(realpath "$2") only=${3:-}; part() { [[ -z $only || $only == "$1" ]]; }
export HOME=/tmp/deck XDG_RUNTIME_DIR=/tmp/run DUO_PROBE=/tmp/probe; mkdir -p "$HOME/.local/share" "$HOME/.config/duoshine/sunshine" $XDG_RUNTIME_DIR; chmod 700 $XDG_RUNTIME_DIR
cp -r "$package" "$HOME/.local/share/duoshine"
eval "$(dbus-launch --sh-syntax)"
pipewire >/tmp/pipewire.log 2>&1 & sleep 1; wireplumber >/tmp/wireplumber.log 2>&1 & pipewire-pulse >/tmp/pulse.log 2>&1 & sleep 2

echo "== Gamescope: $(gamescope --version 2>&1 | grep -o 'version.*' | head -1), output 3840x2160"
# A seat without a login screen
SEATD_VTBOUND=0 seatd >/tmp/seatd.log 2>&1 & sleep 1
export WLR_LIBINPUT_NO_DEVICES=1 LIBSEAT_BACKEND=seatd GAMESCOPE_SCRIPT_PATH=/usr/share/gamescope/scripts:/etc/gamescope/scripts
export GAMESCOPE_PATCHED_EDID_FILE=$HOME/.config/gamescope/edid.bin
# A script of the user's that needs one of SteamOS's own, such as people write for their TV. Without those, Gamescope would end.
mkdir -p "$HOME/.config/gamescope/scripts"; echo 'info("the user script ran")' >"$HOME/.config/gamescope/scripts/99-user.lua"
"${GAMESCOPE:-gamescope}" --backend headless -W 3840 -H 2160 -w 1920 -h 1080 -r 60 --xwayland-count 2 -- bash -c 'env | grep -E "DISPLAY" >/tmp/gs-env; exec sleep 3000' >/tmp/gamescope.log 2>&1 & gamescope=$!
fine=1
alive() { kill -0 $gamescope 2>/dev/null || { [[ -z $fine ]] || echo "!! GAMESCOPE HAS ENDED ($1): $(grep -a Assert /tmp/gamescope.log | tail -1)"; fine=; }; }
sleep 5; alive "at the start"; [[ $fine ]] || { tail -20 /tmp/gamescope.log; exit 1; }; grep -aq 'the user script ran' /tmp/gamescope.log && echo 'the user script ran' || { echo '!! THE USER SCRIPT DID NOT RUN'; fine=; }; cat /tmp/gs-env; pgrep -a gamescope | head -2
# A stand-in game on the display that games get, with marks at its edges to see whether anything is cut off.
DISPLAY=:1 SDL_VIDEODRIVER=x11 SDL_RENDER_DRIVER=software SDL_AUDIODRIVER=dummy ffplay -loglevel error -fs -an -f lavfi -i testsrc2=size=1336x940:rate=60 >/tmp/game.log 2>&1 &
sleep 3
games() { for d in :0 :1 :2 :3; do printf '%s ' "$d"; DISPLAY=$d xwininfo -root 2>/dev/null | grep -E 'geometry'; done; }
echo "== the screens games see before"; games
pw-dump | python3 -c 'import json, sys; [print(n["info"]["props"].get("node.name"), json.dumps((n["info"].get("params") or {}).get("EnumFormat"))[:900]) for n in json.load(sys.stdin) if (n.get("info") or {}).get("props", {}).get("node.name") == "gamescope"]'

# What gamescope-on-own-screen leaves behind for DuoShine, which would let the device change the screen from here on
pgrep -x -n 'gamescope(-wl)?' >$XDG_RUNTIME_DIR/duoshine-gamescope
for word in link login; do bash "$HOME/.local/share/duoshine/bin/duoshine" $word; done
printf '%s\n' 'sunshine_name = Trial' 'capture = gamescope' 'encoder = software' 'hevc_mode = 3' 'upnp = disabled' 'origin_web_ui_allowed = pc' 'min_log_level = 1' >"$HOME/.config/duoshine/sunshine.conf"
cd "$HOME/.local/share/duoshine"
export LP_NATIVE_VECTOR_WIDTH=512 # with less, the software driver can't do PyroWave
export CONFIGURATION_DIRECTORY=$HOME/.config/duoshine LD_LIBRARY_PATH=$PWD/lib DISPLAY=$(sed -n 's/^DISPLAY=//p' /tmp/gs-env | head -1)
[[ -n $DISPLAY ]] || export DISPLAY=:0
bin/sunshine "$HOME/.config/duoshine/sunshine.conf" "credentials_file=$XDG_RUNTIME_DIR/duoshine/sunshine.json" >/tmp/sunshine.log 2>&1 &
for _ in {1..80}; do grep -q "Configuration UI available" /tmp/sunshine.log && break; sleep 0.5; done; sleep 1
echo "== what this system lacks: $(ldd bin/sunshine | grep 'not found' | tr '\n' ' ')"; pgrep -f bin/sunshine >/dev/null || { echo "DuoShine doesn't run:"; tail -5 /tmp/sunshine.log; }
echo "== still the same while nobody plays"; before=$(games); echo "$before"
unset LD_LIBRARY_PATH
pair() { (timeout 40 "$probe" pair 127.0.0.1 1234 & sleep 3; bash bin/duoshine pair 1234 </dev/null; wait); }
pair | tee /tmp/pairing; grep -qx paired /tmp/pairing || { echo "!! pairing failed"; fine=; }
echo "== playing at the inner screen's size, then at the outer's without starting over"
(sleep 5; games >/tmp/during) &
timeout 60 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=30 screen=1336x940 megabits=20 seconds=5 change=sharpness:75 save=/tmp/last.hevc
echo "== the screens games saw while playing"; cat /tmp/during
sleep 2; echo "== and afterwards"; games; alive "after playing"
ffmpeg -v error -y -sseof -0.2 -i /tmp/last.hevc -update 1 -q:v 4 /tmp/last.jpg 2>&1 | head -3; ffmpeg -v error -y -i /tmp/last.hevc -frames:v 1 -q:v 4 /tmp/first.jpg
for f in first last; do [[ -f /tmp/$f.jpg ]] && base64 -w 400 /tmp/$f.jpg | sed "s/^/PICTURE gamescope-$f /"; done
if part folds; then echo "== 40 folds in one game"
folds=$(timeout 200 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=60 screen=1336x940 megabits=20 seconds=1 folds=40 2>&1 | tail -6); echo "$folds"
grep -q "40 folds, 0 without" <<<"$folds" || { echo "!! folding failed"; tail -5 /tmp/sunshine.log; fine=; }
alive "after folding"; fi
if part codecs; then echo "== another codec, 16 times in one game, and starting over in haste"
for how in "turns=h264,hevc rounds=16" "codecs=h264,hevc rounds=16 hasty=1.5"; do
	said=$(timeout 90 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=60 screen=1336x940 megabits=20 seconds=1 $how 2>&1 | grep -vE '^(agreed|event)' | tail -4); echo "$said"
	[[ $said == *" 0 failed, the "* ]] || { echo "!! changing the codec failed"; fine=; }
done
alive "after other codecs"; fi
if part screen; then echo "== a screen made for the device"
# HDR=1 tries HDR too. That needs PyroWave, as the program's own HEVC has none, and a software driver that can do it: Mesa 25.2 can, 26.2 crashes.
codec=hevc hdr=(); [[ -z ${HDR:-} ]] || { codec=pyrowave; hdr=(hdr=true peak=1600); }
root() { DISPLAY=:0 xprop -root "$1" 2>/dev/null | sed -n 's/.* = "\{0,1\}\([^"]*\)"\{0,1\}$/\1/p'; }
game() { DISPLAY=:1 xwininfo -root | sed -n 's/^ *-geometry \([0-9x]*\).*/\1/p'; }
# What Steam's resolution setting does, and again whenever a game starts. With 0 at the end it is for its own menus. For a screen of 1336x940 it calls 1280x720 the native size.
steam() { DISPLAY=:0 xprop -root -f GAMESCOPE_XWAYLAND_MODE_CONTROL 32c -set GAMESCOPE_XWAYLAND_MODE_CONTROL "${3:-1}, $1, $2, 0"; sleep 1.5; }
size() { DISPLAY=:0 xwininfo -root | sed -n 's/^ *-geometry \([0-9x]*\).*/\1/p'; }
is() { [[ $2 == $3 ]] && echo "ok: $1: $2" || { echo "!! $1: $2, NOT $3"; fine=; }; }
within() { local i; for ((i = 0; i < $1 * 5; i++)); do [[ $(size) == "$2" ]] && return; sleep 0.2; done; }
own() { timeout "${1}" "$probe" play 127.0.0.1 game=Desktop codec=$codec speed=60 screen=1336x940 megabits=20 ownScreen=own "${@:2}"; }
touch "$HOME/.config/duoshine/device-screen"; tv=3840x2160; within 8 $tv # the game before this has only just ended
own 60 "${hdr[@]}" seconds=27 >/tmp/own.log 2>&1 & within 20 1336x940; sleep 3
is "the size while playing" "$(size)" 1336x940; is "the size for games" "$(game)" 1336x940
steam 1024 576; is "a smaller size chosen in Steam keeps the device's shape" "$(game)" 1024x720
steam 1280 720; is "Steam's native size is the device's" "$(game)" 1336x940
steam 3840 2160; is "a size left over from the TV is the device's" "$(game)" 1336x940
 [[ -z ${HDR:-} ]] || is "HDR for games" "$(root GAMESCOPE_DISPLAY_SUPPORTS_HDR)" 1
[[ -z ${HDR:-} ]] || is "how bright, for games" "$(edid-decode "$(root GAMESCOPE_DISPLAY_EDID_PATH)" 2>/dev/null | sed -n 's/.*Desired content max luminance: .*(\([0-9]*\)\..*/\1/p')" "1600"
wait %%; tail -4 /tmp/own.log; line=$(grep -a "The stream's picture, 1336x940" /tmp/gamescope.log | tail -1); echo "${line:-!! Gamescope did not say how long the picture takes}"; [[ $line =~ \ 0\.[0-9]*[1-9][0-9]*\ ms\ each|\ [1-9][0-9.]*\ ms\ each ]] || { echo "!! no time from the graphics card"; fine=; }
 within 8 "$tv"; sleep 1; is "every screen after leaving" "$(games)" "$before"
[[ -z ${HDR:-} ]] || is "HDR arrives on the device" "$(grep -c 'event: hdr(true' /tmp/own.log)" 1
[[ -z ${HDR:-} ]] || is "how bright, for the device" "$(sed -n 's/^brightest: \([0-9]*\).*/\1/p' /tmp/own.log)" 1600
echo "== a 4K 120 Hz device on a PC with a 4K 60 Hz screen"
# The two outputs have the same size. Wait for the refresh and both X screens, independent of encoder speed.
timeout 60 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=120 screen=3840x2160 megabits=20 ownScreen=own seconds=12 >/tmp/uhd.log 2>&1 & uhd=$!
confirmed="Gaming Mode is on the device's screen, 3840x2160@120"
for _ in {1..100}; do
	grep -Fq "$confirmed" /tmp/sunshine.log && [[ $(root GAMESCOPE_DISPLAY_REFRESH_RATE_FEEDBACK) == 120 && $(game) == "$tv" && $(size) == "$tv" ]] && break
	sleep 0.2
done
is "the mode offered to Steam" "$(root GAMESCOPE_DISPLAY_MODE_LIST_EXTERNAL)" 3840x2160@120
is "the refresh in use" "$(root GAMESCOPE_DISPLAY_REFRESH_RATE_FEEDBACK)" 120
is "Steam's screen" "$(size)" "$tv"; is "the game's screen" "$(game)" "$tv"
is "DuoShine confirmed the mode" "$(grep -Fc "$confirmed" /tmp/sunshine.log)" 1
python3 - "$(root GAMESCOPE_DISPLAY_EDID_PATH)" <<'PY' || { echo "!! wrong EDID for 4K at 120 Hz"; fine=; }
from pathlib import Path
import sys
edid = Path(sys.argv[1]).read_bytes()
assert len(edid) == 128 * (1 + edid[126])
assert all(sum(edid[i:i+128]) % 256 == 0 for i in range(0, len(edid), 128))
t = edid[54:72]
x, y = t[2] | (t[4] & 240) << 4, t[5] | (t[7] & 240) << 4
hz = int.from_bytes(t[:2], "little") * 10000 / ((x + t[3] + ((t[4] & 15) << 8)) * (y + t[6] + ((t[7] & 15) << 8)))
assert (x, y, round(hz)) == (3840, 2160, 60), "base timing for older readers"
cta = edid[128:256]
assert cta[0] == 2
i, modes, preferred = 4, [], []
while i < cta[2]:
    tag, length = cta[i] >> 5, cta[i] & 31
    block = cta[i+1:i+1+length]
    if tag == 2:
        modes.extend(block)
    if tag == 7 and block[0] == 13:
        preferred.extend(block[1:])
    i += length + 1
assert i == cta[2] and 118 in modes and preferred[0] == 118, "4K120 must be offered and preferred"
PY
steam 1920 1080; is "a lower game resolution stays lower" "$(game)" 1920x1080
steam 1920 1080 0; is "Steam's menus keep the whole screen, which its automatic setting makes smaller" "$(size)" "$tv"
is "Steam keeps its native size" "$(size)" "$tv"
steam 3840 2160; is "native again" "$(game)" "$tv"
wait "$uhd" || { echo "!! 4K probe failed"; fine=; }; tail -4 /tmp/uhd.log
for _ in {1..40}; do
	[[ $(root GAMESCOPE_DISPLAY_REFRESH_RATE_FEEDBACK) == 60 && $(games) == "$before" ]] && break
	sleep 0.2
done
is "the PC's refresh after leaving" "$(root GAMESCOPE_DISPLAY_REFRESH_RATE_FEEDBACK)" 60
is "every screen after 4K" "$(games)" "$before"
own 60 seconds=1 folds=12 2>&1 | tail -2; within 8 "$tv"; sleep 1; is "every screen after folding" "$(games)" "$before"
echo "a device that only starts over, and doesn't say that it leaves:"; own 60 seconds=2 leave=no >/tmp/over.log 2>&1; sleep 8
is "the TV stays dark meanwhile" "$(size)" 1336x940; within 20 "$tv"; sleep 1; is "and has its picture back when nobody comes" "$(games)" "$before"
echo "a device that is suddenly gone:"; own 60 seconds=50 >/tmp/gone.log 2>&1 & within 20 1336x940; sleep 3; pkill -9 -f "play 127.0.0.1"; sleep 25
is "half a minute later it could go on" "$(size)" 1336x940; within 55 "$tv"; sleep 1; is "and after a minute" "$(games)" "$before"
alive "after the device's screen"; fi
if [[ -e /dev/uinput ]]; then
	echo "== controller"
	# The device connects its controller three seconds into the game and stays for about as long. When that is depends on how
	# quickly the game started, so this looks until the controller is there, and gives up once the device has left.
	pad="Sunshine.*(pad|controller|dualsense|xbox)" began=$EPOCHREALTIME; rm -f /tmp/left /tmp/came
	(until [[ -e /tmp/left ]]; do
		for e in /sys/class/input/event*; do printf '/dev/input/%s: %s\n' "${e##*/}" "$(cat "$e/device/name" 2>/dev/null)"; done >/tmp/devices
		grep -qiE "$pad" /tmp/devices && echo "$EPOCHREALTIME" >/tmp/came && break; sleep 0.2
	done) & looking=$!
	timeout 60 "$probe" play 127.0.0.1 game=Desktop codec=hevc speed=30 screen=1336x940 megabits=20 seconds=3 touch=yes | tail -3
	touch /tmp/left; wait $looking
	cat /tmp/devices; [[ ! -e /tmp/came ]] || awk -v a="$began" -v b="$(</tmp/came)" 'BEGIN {printf "the controller came after %.1f s\n", b - a}'
	grep -qiE "$pad" /tmp/devices || { echo "!! no controller all the while"; grep -aiE 'gamepad|uinput|uhid' /tmp/sunshine.log | tail -5 | cut -c1-200; fine=; }
	grep -iE "seat|libinput|device" /tmp/gamescope.log | tail -20 | cut -c1-200
fi
alive "after the controller"
echo "== DuoShine's log"; grep -aE 'gamescope|DuoShine|Error|Fatal|PyroWave|negotiat|pipewire' /tmp/sunshine.log | cut -c1-240 | tail -60
echo "== Gamescope's log"; tail -25 /tmp/gamescope.log | cut -c1-200

alive "at the end"; kill $gamescope 2>/dev/null
# Only this counts as passed: Gamescope still there, and a picture of the asked size that came out of Gamescope.
[[ -n $fine && $(ffprobe -v error -select_streams v -show_entries stream=width,height -of csv=p=0 /tmp/last.hevc 2>/dev/null | tail -1) == [0-9]*,[0-9]* ]]
