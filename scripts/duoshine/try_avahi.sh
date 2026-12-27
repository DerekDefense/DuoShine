#!/bin/bash
# Can a device find the PC when Avahi runs but takes no announcements, as SteamOS has it? And does DuoShine stay silent where
# Avahi does take them? With a real Avahi and two containers in a network of their own.   try_avahi.sh
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 1
docker build -q -t duo-avahi - >/dev/null <<'X' || exit 1
FROM ubuntu:24.04
RUN apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq systemd dbus avahi-daemon avahi-utils python3 procps >/dev/null 2>&1
X
docker network create duo-avahi >/dev/null; trap 'docker rm -f duo-pc >/dev/null 2>&1; docker network rm duo-avahi >/dev/null' EXIT
wrong=0
one() { # what it is, Avahi's settings, what the device should see
	docker rm -f duo-pc >/dev/null 2>&1
	docker run -d --rm --name duo-pc --hostname steamos --network duo-avahi -v "$PWD/steamos:/s:ro" duo-avahi bash -c "mkdir -p /run/dbus /tmp/c; systemd-machine-id-setup 2>/dev/null; $2
		dbus-daemon --system --fork; avahi-daemon -D --no-chroot; sleep 1; python3 /s/duoshine-announce /tmp/c; sleep 60" >/dev/null
	sleep 5
	seen=$(docker run --rm --network duo-avahi duo-avahi bash -c 'mkdir -p /run/dbus; dbus-daemon --system --fork; avahi-daemon -D --no-chroot 2>/dev/null; sleep 1; timeout 5 avahi-browse -rpt _nvstream._tcp' | grep '^=' | cut -d';' -f4,9)
	if [[ $seen =~ $3 ]]; then echo "ok    $1: ${seen:-nothing}"; else echo "WRONG $1: ${seen:-nothing}"; docker logs duo-pc 2>&1 | tail -5; wrong=1; fi
}
one "with SteamOS's settings the device sees" "sed -i -E 's/^#?(disable-publishing|disable-user-service-publishing)=.*/\1=yes/; s/^#?(publish-addresses|publish-workstation|publish-domain)=.*/\1=no/' /etc/avahi/avahi-daemon.conf" '^steamos-[0-9a-f]{8};47989$'
one "with Avahi's own settings DuoShine leaves it to Sunshine" true '^$'
exit $wrong
