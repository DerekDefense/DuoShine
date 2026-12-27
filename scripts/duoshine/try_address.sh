#!/bin/bash
# With a VPN on, does the PC still show its address in the home network?   sudo try_address.sh
set -euo pipefail
address() { HOME=/tmp/nobody bash "$(dirname "$0")/../../steamos/duoshine" address; }
home=$(address); [[ $home =~ ^[0-9]+(\.[0-9]+){3}$ ]] || { echo "WRONG no address: $home"; exit 1; }
# For a try it is enough when a VPN takes the traffic to one address.
ip tuntap add dev tryvpn mode tun; trap 'ip link del tryvpn' EXIT
ip addr add 10.14.0.2/16 dev tryvpn; ip link set tryvpn up; ip route add 1.1.1.1/32 dev tryvpn
[[ $(ip -4 route get 1.1.1.1) == *"src 10.14.0.2"* ]] || { echo "WRONG the VPN takes nothing"; exit 1; }
[[ $(address) == "$home" ]] && echo "ok    the address is the one at home" || { echo "WRONG with a VPN on it shows $(address)"; exit 1; }
