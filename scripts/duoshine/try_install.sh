#!/bin/bash
# Installs the published 1.0.0, updates it to a new package, installs that one afresh, pairs, and uninstalls, as a user would.
# Then DuoShine finds a new version on a pretend GitHub, refuses it while it isn't signed by its maker, and installs it when it is.
# For a machine with a systemd user session and PipeWire, as an ordinary user who may use sudo.   try_install.sh PACKAGE.tar.gz [PROBE]
set -uo pipefail
package=$(realpath "$1") probe=${2:+$(realpath "$2")}
cd "$(dirname "$0")/../.."
fails=0 at=$HOME/.local/share/duoshine config=$HOME/.config/duoshine rules=/etc/udev/rules.d/60-duoshine.rules
state=$config/sunshine/sunshine_state.json; work=$(mktemp -d); trap 'sudo pkill -f pretend_github.py; sudo sed -i "/pretend GitHub/d" /etc/hosts; sudo rm -rf "${work:?}"' EXIT
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)} PATH=$HOME/.local/bin:$PATH DUO_PROBE=$work/probe
memory=$XDG_RUNTIME_DIR/duoshine
check() { if eval "$2"; then echo "ok    $1"; else echo "WRONG $1"; fails=$((fails + 1)); fi; }
# The settings and the devices have a port each, opened side by side, and on a slow machine not at the same moment.
answers() { for _ in {1..60}; do curl -sk -o /dev/null https://127.0.0.1:47990 && curl -s -o /dev/null http://127.0.0.1:47989/serverinfo && return; sleep 0.5; done; return 1; }
seated() { echo "$1" | script -qec "$2" /dev/null; } # as if someone sat in front of it
password() { duoshine web | awk '/^password:/ {print $2}'; }
login() { curl -sk -o /dev/null -w '%{http_code}' -u "duoshine:$1" https://127.0.0.1:47990/api/clients/list; }
devices() { python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["root"]["named_devices"])' "$state" 2>/dev/null; } # nothing before the first
pair() { local what=$1 # with the real thing where there is one
	[[ -n $probe ]] || { echo "-- no probe here, so nothing is paired"; return; }
	(timeout 40 "$probe" pair 127.0.0.1 1234 & sleep 3; duoshine pair 1234 </dev/null; wait) | tee "$work/pairing"; check "$what" 'grep -qx paired "$work/pairing"'
}

echo "== duoshine-filter, with made-up names"
mkdir -p "$work/made-up/sunshine"; echo 'sunshine_name = Den-PC' >"$work/made-up/sunshine.conf"
echo '{"root": {"named_devices": [{"name": "Mika’s Duo"}, {"name": "60"}]}}' >"$work/made-up/sunshine/sunshine_state.json"
filtered() { python3 steamos/duoshine-filter "$work/made-up" /home/deck deck steamdeck <<<"$1"; }
goes() { local from=$1 to=$2; check "'$from' becomes '$to'" '[[ $(filtered "$from") == "$to" ]]'; }
stays() { goes "$1" "$1"; }
goes "/home/deck/x, /run/media/deck/SD, deck@steamdeck, SteamDeck.local" "~/x, /run/media/<account>/SD, <account>@<computer>, <computer>.local"
goes "devicename -- Mika’s Duo at Den-PC" "devicename -- <device> at <computer>"
goes "[192.168.178.23]:47998, fe80::1ff:fe23:4567:890a%wlan0, 2001:db8::17: Ping" "[<address>]:47998, <address>%wlan0, <address>: Ping"
goes "AA:bb:CC:dd:EE:ff dev_AA_BB_CC_DD_EE_FF enx001122334455" "<address> dev_<address> enx<address>"
stays "Steam Deck, SteamOS 3.10 20261201.1, deckhand, 2670x1878@120, 60 fps, hevc_vaapi, radeonsi, 0x1002:0x7550"
stays "2026.516.143833, version 25.2.0.1, v1.2.3.4, 580.95.05, 6.11.11-valve12-1-neptune, 12:34:56, 0000:03:00.0, std::dead, 127.0.0.1"

echo "== 1.0.0 as it was published, then updated"
curl -fsSL --retry 5 https://raw.githubusercontent.com/DerekDefense/DuoShine/v1.0.0/steamos/install.sh | bash | tail -4
check "1.0.0 runs" 'answers && [[ $(duoshine version) == 1.0.0 ]]'
pair "a device is paired with 1.0.0"; echo "# mine" >>"$config/sunshine.conf"
old=$(sed -nE 's/.*"password": "([^"]*)".*/\1/p' "$config/local.json") before=$(devices)
check "the paired device is in its list" '[[ -z $probe || -n $before ]]'
check "it has a password on the disk" '[[ -n $old && $(login "$old") == 200 ]]'
bash steamos/install.sh "$package" | tail -4
check "the new one runs" 'answers && [[ $(duoshine version) == "$(tar -xOzf "$package" share/VERSION)" && $(duoshine status) == *version* ]]'
no_password() { ! grep -rqF -e "$1" -e '"salt"' -e '"password"' "$config" && [[ -n $1 && ! -e $config/local.json ]]; }
now=$(password)
entry=$HOME/.local/share/applications/duoshine.desktop
check "the app menu has its entry, whose program and icon are there" 'desktop-file-validate "$entry" && [[ -x $(sed -nE "s/^Exec=\"(.*)\" open$/\1/p" "$entry") && -s $(sed -n "s/^Icon=//p" "$entry") ]]'
check "no password and no hash of one is left on the disk" 'no_password "$old" && no_password "$now"'
check "the paired devices and the settings are the same" '[[ $(devices) == "$before" ]] && grep -q "# mine" "$config/sunshine.conf"'
check "duoshine web shows a password that works, and the old one doesn't" '[[ -n $now && $(login "$now") == 200 && $(login "$old") == 401 ]]'
check "it lies in memory, for this account only" '[[ $(stat -f -c %T "$memory") == tmpfs && $(stat -c %a "$memory" "$memory/login.json" "$memory/sunshine.json" | xargs) == "700 600 600" ]]'
duoshine restart; answers
check "after a restart there is another one, which works" '[[ $(password) != "$now" && $(login "$(password)") == 200 && $(login "$now") == 401 ]]'
check "and the devices are still paired" '[[ $(devices) == "$before" ]]'
pair "a device can be paired after the update"
private() { # what of this PC can be seen in what comes in
	grep -wiF -e "$HOME" -e "$(id -un)" -e "$(uname -n)" -e "$(duoshine address)"
}
check "duoshine log --unfiltered shows the PC's name" 'duoshine log --unfiltered 400 | private >/dev/null'
check "duoshine log and duoshine check don't" '! { duoshine log 400; duoshine check; } | private'
echo y | duoshine extras dualsense | tail -1
said=$(duoshine uninstall </dev/null)
check "uninstalling without a terminal leaves the DualSense file and says so" '[[ -e $rules && $said == *"sudo rm $rules"* ]]'

nothing_left() { [[ ! -e $at && ! -e $config && ! -e $memory && ! -e $HOME/.local/bin/duoshine && ! -e $entry ]] && ! systemctl --user is-active --quiet duoshine.service; }
check "and nothing else" nothing_left
echo "== afresh"
bash steamos/install.sh "$package" | tail -4; answers
check "it runs, with a password that works and isn't on the disk" '[[ $(login "$(password)") == 200 ]] && no_password "$(password)"'
pair "a device is paired"; before=$(devices); duoshine restart; answers
check "after a restart it is still paired, and the password works" '[[ $(devices) == "$before" && $(login "$(password)") == 200 ]]'
duoshine stop; check "stopped, duoshine web says so" '[[ $(duoshine web) == *"isn'"'"'t running"* ]]'
said=$(seated n "duoshine uninstall --keep-pairings")
check "in a terminal it asks about the DualSense file, and a no leaves it" '[[ -e $rules && $said == *"needs your password"*"sudo rm $rules"* && -e $config ]]'
bash steamos/install.sh "$package" | tail -4; answers
check "installed again, the kept pairings are there" '[[ $(devices) == "$before" ]]'
said=$(seated y "duoshine uninstall")
check "a yes removes it, and nothing is left" '[[ ! -e $rules && $said != *"sudo rm"* ]] && nothing_left'
echo "== updating by itself"
bash steamos/install.sh "$package" | tail -1; answers
before=$(devices); pair "a device is paired"; before=$(devices)
is() { duoshine update state | python3 -c 'import json, sys
found = json.load(sys.stdin)
for name in sys.argv[1].split("."): found = (found or {}).get(name)
print(found)' "$1"; }
until_is() { for _ in {1..120}; do [[ $(is "$1") == "$2" ]] && return; sleep 1; done; return 1; }
check "it looks once a day unless told otherwise, and prereleases don't count" '[[ $(is automatic) == True && $(is prereleases) == False ]]'
duoshine update automatic off >/dev/null; duoshine restart; answers
check "a choice is still there after a restart" '[[ $(is automatic) == False ]]'; duoshine update automatic on >/dev/null
check "a version that isn't on offer isn't installed" '[[ $(duoshine update install 9.9.9) == *refused* ]]'
mkdir "$work/broken"; tar -xzf "$package" -C "$work/broken"; printf '#!/bin/bash\nexit 1\n' >"$work/broken/bin/sunshine"; tar -czf "$work/broken.tar.gz" -C "$work/broken" .
was=$(duoshine version); said=$(bash steamos/install.sh "$work/broken.tar.gz"); echo "$said" | tail -1
check "one that doesn't start is taken back, and the one before runs as it was" '[[ $said == *"you still have the one from before"* ]] && answers && [[ $(duoshine version) == "$was" && $(devices) == "$before" ]]'
"$at/bin/duoshine" update run 9.9.9; check "if installing goes wrong, the reason is shown" '[[ $(is failed) == *"9.9.9 couldn"* ]]'
next=99.0.0-beta.1 web=$work/github # a prerelease, because its number has more in it than digits
panel() { PYTHONPATH=$work/stand-in python3 -c 'import asyncio, json, sys
sys.path.append("decky")
import main
print(json.dumps(asyncio.run(main.Plugin().update(*sys.argv[1:]))))' "$@"; } # what Decky runs for the panel
mkdir "$work/stand-in"; echo 'import os; DECKY_USER_HOME = os.environ["HOME"]' >"$work/stand-in/decky.py"
mkdir "$work/next"; tar -xzf "$package" -C "$work/next"; echo $next >"$work/next/share/VERSION"; mkdir "$work/files"; tar -czf "$work/files/duoshine-steamos.tar.gz" -C "$work/next" .
sed -E "s/^VERSION=.*/VERSION=$next/; s/^SHA256=.*/SHA256=$(sha256sum <"$work/files/duoshine-steamos.tar.gz" | cut -d' ' -f1)/" steamos/install.sh >"$work/files/install.sh"
sudo python3 scripts/duoshine/pretend_github.py "$web" $next "$work"/files/* >"$work/github.log" 2>&1 &
for _ in {1..40}; do [[ -e $web/ready ]] && break; sleep 0.5; done; sudo chmod a+rx "$web"
sudo cp "$web/web.pem" /usr/local/share/ca-certificates/pretend-github.crt; sudo update-ca-certificates >/dev/null 2>&1
echo "127.0.0.1 api.github.com github.com release-assets.githubusercontent.com # pretend GitHub" | sudo tee -a /etc/hosts >/dev/null
duoshine update prereleases on >/dev/null; duoshine update check >/dev/null; until_is checking False
check "a new version without its maker's signature isn't offered" '[[ $(is available) == None && $(is trouble) == *"$next is on GitHub, but isn"* ]]'
"$at/bin/duoshine" update run $next; check "nor installed" '[[ $(is failed) == *"signed by DuoShine"* && $(duoshine version) == "$was" ]]'
cp "$web/key.pub" "$at/share/sunshine/release-key.pub"
duoshine update check >/dev/null; until_is checking False; newest=$(is available.version)
check "with it, it is" '[[ $newest == "$next" && $(is trouble) == None ]]'
check "duoshine update says the same and changes nothing" '[[ $(duoshine update </dev/null) == *"The newest is:     $next"*"Nothing was changed."* && $(duoshine version) == "$was" ]]'
duoshine update skip "$newest" >/dev/null; check "it can be skipped" '[[ $(is available.skipped) == True ]]'
panel install "$newest" | cut -c1-300
for _ in {1..150}; do [[ $(duoshine version) == "$next" ]] && break; sleep 1; done; sleep 3
check "after a yes it is $next, and runs" 'answers && [[ $(duoshine version) == "$next" ]]'
check "its settings and paired devices are the same" '[[ $(devices) == "$before" && -s $config/sunshine.conf ]]'
[[ $(duoshine version) == "$next" ]] || { journalctl --user -u duoshine-update-run --no-pager | tail -20; cat "$config/sunshine/update.log"; duoshine update state; tail -5 "$work/github.log" "$web/log"; }
duoshine uninstall </dev/null >/dev/null; check "nothing is left" nothing_left
echo "$fails wrong"; exit $((fails > 0))
