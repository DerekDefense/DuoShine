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
exec sleep 1000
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
older; said=$(seated n "screen on 1336x940@120"); sleep 2
check "in a terminal 'on' asks, and a no changes nothing" '[[ $said == *"A running game is closed"*"Nothing was changed."* && $(screen state) == off ]]'; is "after the no" STOCK
older; screen on 1336x940@120; is "after 'on'" OWN
check "it was given the made-up screen and SteamOS's own words" 'grep -q "OWN .*--xwayland-count 2.*--backend headless -W 1336 -H 940 -r 120 --hdr-enabled" /tmp/ran'
check "it looks for scripts where SteamOS has them" 'grep -q "OWN .*scripts=/usr/share/gamescope/scripts:/etc/gamescope/scripts$" /tmp/ran && ! grep -q "STOCK .*scripts=/" /tmp/ran'
sleep 7; check "after its trial the mark is gone" '[[ ! -e /run/user/0/duoshine-screen.trial ]]'
begun=$SECONDS; screen off | sed 's/^/      /'; check "'off' too early waits for Steam's minute ($((SECONDS - begun)) s)" '((SECONDS - begun > 40))'; is "after 'off'" STOCK
check "SteamOS counted no short session" '[[ ! -s /tmp/steamos-short-session-tracker ]]'
for how in hang broken dies3; do
	echo $how >/tmp/mode-OWN; older; screen on 1336x940@120; sleep 1; is "Gamescope: $how" STOCK 25; screen | sed 's/^/      /'
	check "the switch is off, and the panel can say why" '[[ $(screen state) == off && $(screen why) == *"within a minute"* ]]'
	check "the reason is kept for the report" 'grep -q "within a minute" "$HOME/.config/duoshine/own-screen.txt"'; rm -f "$HOME/.config/duoshine/own-screen.txt"
done
# The trial is 6 seconds here and a minute in earnest, so whatever got through it must look a minute old to SteamOS too.
(while sleep 0.3; do [[ -e /run/user/0/duoshine-screen && ! -e /run/user/0/duoshine-screen.trial ]] && older; done) & clock=$!
echo dies9 >/tmp/mode-OWN; older; screen on 1336x940@120; sleep 5; is "it keeps failing after its trial" STOCK 100; screen | sed 's/^/      /'
kill $clock
rm /tmp/mode-OWN; older; screen on 1336x940@120; is "on again" OWN; sleep 7; older
rm -rf "${to:?}/gamescope"; systemctl --user stop gamescope-session.target; is "DuoShine deleted while on" STOCK
mkdir -p "$to/gamescope/path"; cp "$here/steamos/gamescope/gamescope-on-own-screen" "$to/gamescope/path/gamescope"; sed 's/NAME:-STOCK/NAME:-OWN/' /tmp/bin/gamescope >"$to/gamescope/gamescope"; chmod +x "$to/gamescope/gamescope" "$to/gamescope/path/gamescope"; older; screen off >/dev/null; sleep 1
older; seated y "screen on 1336x940@120" >/dev/null; is "'on' in a terminal, after a yes" OWN; sleep 7; older
said=$(seated n "screen off"); sleep 2; check "'off' asks too, and a no changes nothing" '[[ $said == *"Nothing was changed."* && $(screen state) == 1336x940@120 ]]'; is "after the no" OWN
touch "$to/bin/sunshine"; said=$(seated n uninstall); check "so does uninstalling, and a no keeps everything" '[[ $said == *"Nothing was changed."* && -e $to/bin/duoshine && $(screen state) == 1336x940@120 ]]'; is "after the no" OWN
older; seated y "screen off" >/dev/null; is "'off' in a terminal, after a yes" STOCK
echo "-- Desktop Mode"; older; touch /tmp/desktop; systemctl --user stop gamescope-session.target; wait $login
said=$(seated "" "screen on 1336x940@120"); check "nothing is asked there" '[[ $said == *"Ready. Return to Gaming Mode now"* ]]'; check "'on' starts nothing there" '! systemctl --user is-active --quiet gamescope-session.service'
rm /tmp/desktop; login_screen & login=$!; is "back to Gaming Mode" OWN; older
touch /tmp/desktop; systemctl --user stop gamescope-session.target; wait $login; screen off | sed 's/^/      /'; rm /tmp/desktop; login_screen & is "off in Desktop Mode, then back" STOCK
rm /etc/sddm.conf.d/zz.conf; older; screen on 1336x940@120 | sed 's/^/      /'; check "without automatic login nothing is ended" 'systemctl --user is-active --quiet steam-launcher.service && [[ $(cat /tmp/now) == STOCK ]]'
check "Steam was never set up afresh" '! ls -d $HOME/dot-steam.bak.* 2>/dev/null'
printf '[Autologin]\nRelogin=true\n' >/etc/sddm.conf.d/zz.conf; older; screen off >/dev/null; is "off again" STOCK; older; screen on 1336x940@120; is "on once more" OWN; sleep 7; older
seated y uninstall | sed 's/^/      /'; is "uninstalled in a terminal, after a yes" STOCK; check "nothing is left" '[[ ! -e $to ]]'
echo "short sessions counted at the end: $(cat /tmp/steamos-short-session-tracker 2>/dev/null | wc -l)"
touch /tmp/desktop; kill $manager 2>/dev/null; echo "$fails wrong"; exit $((fails > 0))
