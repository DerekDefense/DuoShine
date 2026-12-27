#!/bin/bash
# Tries `duoshine screen` with SteamOS's own session: Valve's unit files and scripts, unchanged, under a real systemd user
# manager. Only Gamescope, Steam and the login screen are stand-ins.   sudo try_session.sh FOLDER_WITH_VALVES_FILES
# They are public: git clone --depth 1 -b jupiter-main/gamescope https://github.com/Jovian-Experiments/pkgbuilds-mirror
set -uo pipefail
here=$(cd "$(dirname "$0")/../.." && pwd) valve=$(realpath "$1")
if [[ -z ${INSIDE:-} ]]; then INSIDE=1 exec unshare -m "$0" "$valve"; fi

# A machine of its own, as far as this needs one
mount --make-rprivate /
exec {files}<"$valve"     # held open, because /tmp is about to be covered and they may well be in there
for d in /run /tmp /etc/sddm.conf.d /usr/lib/steamos /usr/share/gamescope/scripts; do [[ -d $d ]] || made+=("$d"); mkdir -p "$d"; mount -t tmpfs tmpfs "$d"; done
mkdir -p /run/systemd/system /run/user/0 /tmp/bin; chmod 700 /run/user/0
export XDG_RUNTIME_DIR=/run/user/0 HOME=/tmp/deck DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/0/bus PATH=/tmp/bin:$PATH
units=$HOME/.local/share/systemd/user; to=$HOME/.local/share/duoshine; mkdir -p "$units" "$to/bin" "$to/gamescope/path" "$HOME/.steam" /tmp/valve
cp /proc/$$/fd/$files/* /tmp/valve/; valve=/tmp/valve
[[ -s $valve/gamescope-session.service ]] || { echo "Valve's files aren't there"; exit 1; }
cp "$valve"/*.service "$valve"/*.target "$units/"
cp "$valve"/{gamescope-session,steam-launcher,steam-short-session-tracker} /usr/lib/steamos/; cp "$valve/start-gamescope-session" /tmp/bin/; chmod +x /usr/lib/steamos/* /tmp/bin/*
cp "$here"/steamos/duoshine{,-screen} "$to/bin/"; cp "$here/steamos/gamescope/gamescope-on-own-screen" "$to/gamescope/path/gamescope"
printf '[Autologin]\nRelogin=true\n' >/etc/sddm.conf.d/zz.conf
touch "$HOME/.steam/registry.vdf"

# Stand-ins. Gamescope tells the session its displays through the socket after -R.
cat >/tmp/bin/gamescope <<'X'
#!/bin/bash
[[ $1 == --help ]] && exit 0
name=${NAME:-STOCK}; echo "$(date +%s) $name $* scripts=${GAMESCOPE_SCRIPT_PATH-}" >>/tmp/ran; echo $name >/tmp/now
mode=$(cat "/tmp/mode-$name" 2>/dev/null)
while (($#)); do [[ $1 == -R ]] && socket=$2; shift; done
[[ $mode == hang ]] && exec sleep 1000
[[ $mode == broken ]] && exit 1
echo ":0 gamescope-0" >"$socket"
[[ $mode == dies* ]] && { sleep "${mode#dies}"; exit 1; }
sleep 1000 & wait
X
sed 's/NAME:-STOCK/NAME:-OWN/' /tmp/bin/gamescope >"$to/gamescope/gamescope"
printf '#!/bin/bash\nexec sleep 1000\n' >/tmp/bin/steam
for f in logger kwriteconfig6 dbus-update-activation-environment; do printf '#!/bin/bash\nexit 0\n' >/tmp/bin/$f; done
chmod +x /tmp/bin/* "$to/gamescope/gamescope" "$to/gamescope/path/gamescope"

# Without whatever else this PC starts for its user
/usr/lib/systemd/systemd --user --unit=basic.target >/tmp/manager.log 2>&1 & manager=$!; sleep 3
systemctl --user set-environment PATH="$PATH" DUOSHINE_TRIAL=6
login_screen() { while :; do start-gamescope-session >>/tmp/session.log 2>&1; [[ -e /tmp/desktop ]] && exit; sleep 0.5; done; }
screen() { bash "$to/bin/duoshine-screen" "$@" </dev/null; }              # as the panel does it, which has asked already
seated() { echo "$1" | script -qec "bash $to/bin/duoshine $2" /dev/null; } # as if someone sat in front of it
older() { touch -d '2 minutes ago' /tmp/steamos-short-session-start; }     # as if Steam had been running for a while
fails=0
is() { # what, wanted, seconds to wait
	for _ in $(seq $((${3:-15} * 2))); do [[ $(cat /tmp/now) == "$2" ]] && systemctl --user is-active --quiet steam-launcher.service && break; sleep 0.5; done
	if [[ $(cat /tmp/now) == "$2" ]] && systemctl --user is-active --quiet steam-launcher.service; then echo "ok    $1: $2, with Steam"; else echo "WRONG $1: wanted $2, is $(cat /tmp/now), Steam $(systemctl --user is-active steam-launcher.service)"; fails=$((fails + 1)); fi
}
check() { if eval "$2"; then echo "ok    $1"; else echo "WRONG $1"; fails=$((fails + 1)); fi; }

login_screen & login=$!; is "a normal start" STOCK
if ((fails)); then echo "Nothing starts here, so there is nothing to try."; tail -15 /tmp/manager.log; tail -5 /tmp/session.log; systemctl --user --no-pager list-jobs 2>&1 | head; exit 1; fi
check "SteamOS refuses a restart of its session by hand" '! systemctl --user restart gamescope-session.service 2>/dev/null'
flag=$HOME/.config/duoshine/device-screen
again() { older; systemctl --user stop gamescope-session.target; sleep 1; }   # Gaming Mode ends on purpose, and starts again
crash() { older; systemctl --user kill --kill-whom=main -s KILL gamescope-session.service; sleep 1; }
is_state() { check "$1: the switch says $2" "[[ \$(screen state) == $2 ]]"; }
older; said=$(seated n "screen on"); sleep 2
check "in a terminal 'on' asks, and a no changes nothing" '[[ $said == *"A running game is closed"*"Nothing was changed."* && $(screen state) == off ]]'; is "after the no" STOCK
touch /tmp/steamos-short-session-start; screen on >/tmp/said & waiting=$!; sleep 3
check "when Steam has only just started, it says how long it waits" '[[ $(screen state) =~ ^waiting\ [56][0-9]$ && $(</tmp/said) == *"restarts in 6"* && ! -e $flag ]]'
check "a second 'on' doesn't restart it twice" '[[ $(screen on) == *"already"* ]]'
begun=$SECONDS; screen cancel; wait $waiting; check "'cancel' changes nothing, and ends the wait at once" '((SECONDS - begun < 4)) && [[ $(</tmp/said) == *"Nothing was changed." && $(screen state) == off ]]'; is "after 'cancel'" STOCK
touch -d '57 seconds ago' /tmp/steamos-short-session-start; screen on; is "after its first minute, by itself" OWN; screen off >/dev/null; again; is "off" STOCK
older; screen on; is "after 'on'" OWN; is_state "after 'on'" on
check "it was given SteamOS's own words and nothing else" '[[ $(grep "OWN " /tmp/ran | tail -1 | sed "s/.* --generate/--generate/; s/scripts=.*//; s/gamescope\.[^ ]*//g") == "$(grep "STOCK " /tmp/ran | tail -1 | sed "s/.* --generate/--generate/; s/scripts=.*//; s/gamescope\.[^ ]*//g")" ]]'
check "it looks for scripts where SteamOS has them" 'grep -q "OWN .*scripts=/usr/share/gamescope/scripts:/etc/gamescope/scripts$" /tmp/ran && ! grep -q "STOCK .*scripts=/" /tmp/ran'
again; is "ended on purpose in its first minute" OWN; check "and it is still new" '[[ -e $flag.new ]]'
sleep 7; check "after its trial the mark is gone" '[[ ! -e $flag.trial ]]'
again; is "ended on purpose after its trial" OWN; check "now it is no longer new" '[[ ! -e $flag.new ]]'
sleep 7; crash; is "Gamescope ends after its trial, as SteamOS's own may too" OWN; sleep 7
echo another-start >"$flag.last"; crash; is "the PC lost its power, but it had worked before" OWN; is_state "after that" on
begun=$SECONDS; screen off | sed 's/^/      /'; check "'off' ends nothing, and waits for nothing" '((SECONDS - begun < 5)) && [[ $(cat /tmp/now) == OWN ]]'; is_state "after 'off'" off
again; is "after 'off', with the next start" STOCK
check "SteamOS counted no short session" '[[ ! -s /tmp/steamos-short-session-tracker ]]'
wrong() { is "$1" STOCK "${3:-25}"; screen | sed 's/^/      /'
	check "the switch is off, and the panel can say why" '[[ $(screen state) == off && $(screen why) == *"'"$2"'"* ]]'
	check "the reason is kept for the report" 'grep -q "'"$2"'" "$HOME/.config/duoshine/own-screen.txt"'; rm -f "$HOME/.config/duoshine/own-screen.txt"; }
for how in hang broken dies3; do echo $how >/tmp/mode-OWN; older; screen on; sleep 1; wrong "Gamescope: $how" "within a minute"; done
rm /tmp/mode-OWN
older; screen on; is "on again" OWN; sleep 7; echo another-start >"$flag.last"; crash; wrong "the PC was switched off by force the first time" "by force"
older; screen on; is "on again" OWN; sleep 7; : >"$flag.switching"; crash; wrong "Gamescope ended while it changed the screen" "changed the screen"
older; screen on; is "on again" OWN; sleep 7; : >"$flag.switching"; again; is "Gaming Mode was ended on purpose just then" OWN; screen off >/dev/null; again; is "off" STOCK
# The trial is 6 seconds here and a minute in earnest, so whatever got through it must look a minute old to SteamOS too.
(while sleep 0.3; do [[ -e $flag && ! -e $flag.trial ]] && older; done) & clock=$!
echo dies9 >/tmp/mode-OWN; older; screen on; sleep 5; wrong "it keeps failing after its trial" "six times" 100
kill $clock
rm /tmp/mode-OWN; older; screen on; is "on again" OWN; sleep 7
rm -rf "${to:?}/gamescope"; again; is "DuoShine deleted while on" STOCK
mkdir -p "$to/gamescope/path"; cp "$here/steamos/gamescope/gamescope-on-own-screen" "$to/gamescope/path/gamescope"; sed 's/NAME:-STOCK/NAME:-OWN/' /tmp/bin/gamescope >"$to/gamescope/gamescope"; chmod +x "$to/gamescope/gamescope" "$to/gamescope/path/gamescope"; screen off >/dev/null
older; seated y "screen on" >/dev/null; is "'on' in a terminal, after a yes" OWN; sleep 7; screen off >/dev/null; again; is "off" STOCK
echo "-- the switch of 1.3.1 was on when this version came"; echo 2670x1878@120 >/run/user/0/duoshine-screen; mkdir -p /run/user/0/systemd/user/gamescope-session.service.d
printf '[Service]\nEnvironment=PATH=%s\n' "$to/gamescope/path:$PATH" >/run/user/0/systemd/user/gamescope-session.service.d/duoshine.conf; systemctl --user daemon-reload
is_state "until the PC starts anew" on; again; is "Gaming Mode starts" STOCK; older; screen off >/dev/null; is "after 'off'" STOCK; is_state "after 'off'" off
check "nothing of it is left" '[[ -z $(ls /run/user/0/duoshine-screen* /run/user/0/systemd/user/gamescope-session.service.d/duoshine.conf 2>/dev/null) ]]'
echo "-- Desktop Mode"; older; touch /tmp/desktop; systemctl --user stop gamescope-session.target; wait $login
said=$(seated "" "screen on"); check "nothing is asked there" '[[ $said == *"the next time you return to Gaming Mode"* ]]'; check "'on' starts nothing there" '! systemctl --user is-active --quiet gamescope-session.service'; is_state "in Desktop Mode" restart
rm /tmp/desktop; login_screen & login=$!; is "back to Gaming Mode" OWN; is_state "back there" on; older
touch /tmp/desktop; systemctl --user stop gamescope-session.target; wait $login; screen off | sed 's/^/      /'; rm /tmp/desktop; login_screen & is "off in Desktop Mode, then back" STOCK
rm /etc/sddm.conf.d/zz.conf; older; screen on | sed 's/^/      /'; check "without automatic login nothing is ended" 'systemctl --user is-active --quiet steam-launcher.service && [[ $(cat /tmp/now) == STOCK ]]'; is_state "until the next start" restart
check "Steam was never set up afresh" '! ls -d $HOME/dot-steam.bak.* 2>/dev/null'
printf '[Autologin]\nRelogin=true\n' >/etc/sddm.conf.d/zz.conf; again; is "on once more" OWN; sleep 7
touch "$to/bin/sunshine"; bash "$to/bin/duoshine" uninstall </dev/null | sed 's/^/      /'; check "uninstalling ends nothing" '[[ $(cat /tmp/now) == OWN ]] && systemctl --user is-active --quiet steam-launcher.service'
again; is "uninstalled, with the next start" STOCK; check "nothing is left" '[[ ! -e $to && -z $(ls -d "$flag"* "$HOME"/.config/systemd/user/gamescope-session* 2>/dev/null) ]]'
echo "short sessions counted at the end: $(cat /tmp/steamos-short-session-tracker 2>/dev/null | wc -l)"
touch /tmp/desktop; kill $manager 2>/dev/null; echo "$fails wrong"; exit $((fails > 0))
