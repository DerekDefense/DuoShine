#!/bin/bash
# Does `duoshine wake` set the wired connection, and only when it may? With a real NetworkManager in a container. Whether a PC then
# wakes can only be seen on a PC.   try_wake.sh
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 1
docker build -q -t duo-wake - >/dev/null <<'X' || exit 1
FROM ubuntu:24.04
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends network-manager polkitd dbus iproute2 procps >/dev/null 2>&1 && useradd -m deck
X
docker run --rm --privileged --network none -v "$PWD/steamos:/s:ro" duo-wake bash -c '
	exec 2>&1; wrong=0 card=/tmp/cards/wired0/device/power key=802-3-ethernet.wake-on-lan rules=/etc/polkit-1/rules.d/1.rules
	mkdir -p /run/dbus $card /tmp/cards/other; echo enabled >$card/wakeup; dbus-daemon --system --fork
	ip link add wired0 type veth peer name far0; ip link set far0 up; mount -o remount,ro /sys # so that it does not wait for udev
	printf "[main]\nplugins=keyfile\n[keyfile]\nunmanaged-devices=interface-name:far0\n[logging]\nlevel=DEBUG\n" >/etc/NetworkManager/NetworkManager.conf; rm -f /usr/lib/NetworkManager/conf.d/*managed*
	may() { echo "polkit.addRule(function(a, s) { if (a.id.indexOf(\"org.freedesktop.NetworkManager\") == 0 && s.user == \"deck\") return polkit.Result.$1; });" >$rules; pkill -x polkitd; sleep 0.3; (/usr/lib/polkit-1/polkitd --no-debug >/dev/null 2>&1 &); sleep 1; }
	may AUTH_ADMIN; (NetworkManager --debug >/tmp/nm.log 2>&1 &); sleep 2
	nmcli -g UUID connection show | xargs -rn1 nmcli connection delete uuid >/dev/null
	nmcli connection add type ethernet ifname wired0 con-name cable ipv4.method manual ipv4.addresses 10.77.0.2/24 ipv6.method disabled >/dev/null; nmcli connection up cable >/dev/null
	wake() { runuser -u deck -- env HOME=/home/deck DUOSHINE_CARDS=/tmp/cards bash /s/duoshine-wake "$@" </dev/null; }
	state() { wake state | sed -n 1p; }
	is() { if [[ $2 == $3 ]]; then echo "ok    $1: $2"; else echo "WRONG $1: $2, not $3"; wrong=1; fi; }
	told() { grep -cE "device-reapply.*wake-on-lan.*success" /tmp/nm.log; } # it then tells the card, but not a pretended one
	set_to() { nmcli -g $key connection show cable; }

	wake keep; is "without the right, nothing is changed" "$(set_to) $(state)" "default password"
	may YES; ip monitor link address route dev wired0 >/tmp/seen & sleep 0.3
	wake keep; sleep 0.5; is "with it, the connection waits for the signal" "$(set_to) $(state)" "magic on"
	is "NetworkManager applies it at once" "$(told)" 1
	is "the network goes on meanwhile" "$(wc -l </tmp/seen) $(nmcli -g GENERAL.STATE device show wired0)" "0 100 (connected)"
	wake keep; is "once is enough" "$(told)" 1
	echo disabled >$card/wakeup; is "a card that does not take it" "$(state)" card; echo enabled >$card/wakeup
	mkdir -p /tmp/usb/power /tmp/usb/one; echo enabled >/tmp/usb/power/wakeup; touch /tmp/usb/one/bInterfaceNumber; mv /tmp/cards/wired0/device /tmp/was; ln -s /tmp/usb/one /tmp/cards/wired0/device
	is "a card on USB" "$(state)" on; rm /tmp/cards/wired0/device; mv /tmp/was /tmp/cards/wired0/device
	wake off >/dev/null; wake keep; is "off puts back what was there, and stays off" "$(set_to) $(state)" "default off"
	wake on >/dev/null; is "on again" "$(set_to) $(state)" "magic on"
	wake back; is "uninstalling puts it back too" "$(set_to) $(ls /home/deck/.config/duoshine)" "default "
	nmcli connection modify cable $key broadcast; wake keep; is "what somebody else has set stays" "$(set_to) $(state)" "broadcast other"
	wake back; is "also when uninstalling" "$(set_to)" broadcast
	nmcli connection down cable >/dev/null; is "without a cable" "$(state)" none
	exit $wrong'
