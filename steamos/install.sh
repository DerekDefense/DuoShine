#!/bin/bash
# Installs or updates DuoShine on SteamOS, in the home folder only. No password, nothing outside your home, nothing in the
# way of Gaming Mode. `duoshine uninstall` takes it all away.
#
# It installs exactly one version, the one named here, and only if the package is, to the last bit, the one that was released:
# its checksum is written down here, in the source, and not beside the download. Both lines are filled in when a version is
# published (.github/workflows/release.yml). Get this file from the version's own page or from the README, not from `main`.
VERSION=1.1.0
SHA256=886c511d4adac1d2b2a0b540e8b28b5a96862d6b9791dc146c173291f9fe77eb
set -euo pipefail
: "${HOME:?}"
main() {
	local from=${1:-https://github.com/DerekDefense/DuoShine/releases/download/v$VERSION/duoshine-steamos.tar.gz}   # or a file of your own
	local to=$HOME/.local/share/duoshine config=$HOME/.config/duoshine
	[[ $EUID != 0 ]] || { echo "Please run this as your own user, without sudo."; exit 1; }
	[[ -f $from || -n $VERSION && ${#SHA256} == 64 ]] || { echo "This installer belongs to no released version. The README has the right command."; exit 1; }
	command -v python3 >/dev/null || { echo "python3 is missing, which SteamOS always has. Is this SteamOS?"; exit 1; }

	if ! systemctl --user is-active --quiet duoshine.service && ss -ltn 2>/dev/null | grep -qE ':(47989|47990)\b'; then
		echo "Another Sunshine is already running on this PC, and only one can. Stop it first, then run this again."
		exit 1
	fi

	# Everything is fetched and checked in a folder of its own before anything of the old version is touched.
	local work=$HOME/.local/share/duoshine-new
	trap 'rm -rf "${HOME:?}/.local/share/duoshine-new"' EXIT # whatever happens, nothing half done stays behind
	rm -rf "${HOME:?}/.local/share/duoshine-new"
	mkdir -p "$work/files"
	if [[ -f $from ]]; then echo "Installing $from, unchecked, because it is a file of yours."; cp "$from" "$work/duoshine.tar.gz"; else
		echo "Fetching DuoShine $VERSION…"
		curl -fL --retry 3 --proto =https --progress-bar -o "$work/duoshine.tar.gz" "$from" || { echo "DuoShine $VERSION couldn't be fetched. Nothing was changed."; exit 1; }
		echo "$SHA256  $work/duoshine.tar.gz" | sha256sum -c --quiet >/dev/null 2>&1 || { echo "What was downloaded isn't DuoShine $VERSION as it was released. Nothing was changed."; exit 1; }
	fi
	tar -xzf "$work/duoshine.tar.gz" -C "$work/files" 2>/dev/null || { echo "The package can't be read. Nothing was changed."; exit 1; }
	[[ -x $work/files/bin/sunshine && -x $work/files/bin/duoshine ]] || { echo "The package isn't complete. Nothing was changed."; exit 1; }

	local running=; ! systemctl --user is-active --quiet duoshine.service || running=1
	systemctl --user stop duoshine.service 2>/dev/null || true
	mkdir -p "$to" "$work/old" "$config/sunshine" "$HOME/.config/systemd/user" "$HOME/.local/bin"
	chmod 700 "$config"
	local part
	for part in bin spare share gamescope; do # whole folders are swapped, so no file of an old version is left among the new
		[[ ! -d $to/$part ]] || mv "$to/$part" "$work/old/$part"
		[[ ! -d $work/files/$part ]] || mv "$work/files/$part" "$to/$part"
	done
	if [[ ! -f $config/sunshine.conf ]]; then
		printf '%s\n' "sunshine_name = $(uname -n)" 'capture = gamescope' 'upnp = disabled' 'origin_web_ui_allowed = pc' >"$config/sunshine.conf"
	fi
	"$to/bin/duoshine" link
	local said
	if ! said=$(cd "$to" && CONFIGURATION_DIRECTORY=$config LD_LIBRARY_PATH=$to/lib "$to/bin/sunshine" "$config/sunshine.conf" --version 2>&1); then
		tail -5 <<<"$said"
		if [[ -x $work/old/bin/duoshine ]]; then # the old one goes back as it was
			for part in bin spare share gamescope; do
				[[ ! -d $to/$part ]] || rm -rf "${HOME:?}/.local/share/duoshine/${part:?}"
				[[ ! -d $work/old/$part ]] || mv "$work/old/$part" "$to/$part"
			done
			"$to/bin/duoshine" link
			[[ -z $running ]] || systemctl --user start duoshine.service
			echo "DuoShine${VERSION:+ $VERSION} doesn't start on this PC, so you still have the one from before. Nothing was changed."
		else
			echo "DuoShine is in place but doesn't start on this PC. \`duoshine uninstall\` takes it away again, and running this once more tries again."
			ln -sf "$to/bin/duoshine" "$HOME/.local/bin/duoshine"
		fi
		exit 1
	fi
	ln -sf "$to/bin/duoshine" "$HOME/.local/bin/duoshine"
	cp "$to/share/duoshine.service" "$HOME/.config/systemd/user/"
	if [[ -f $to/share/duoshine.desktop ]]; then # its entry in Desktop Mode's app menu
		mkdir -p "$HOME/.local/share/applications"
		sed "s|@HOME@|$HOME|" "$to/share/duoshine.desktop" >"$HOME/.local/share/applications/duoshine.desktop"
	fi

	# Until December 2026 `duoshine extras hdr` gave the program a special right. It belonged to the file that has just been
	# replaced, so it is gone, and with it the way of capturing that needed it.
	if grep -q '^capture = kms' "$config/sunshine.conf"; then
		sed -i 's/^capture = kms.*/capture = gamescope/' "$config/sunshine.conf"
		echo "\`duoshine extras hdr\` is no more, and the special right it gave is taken back. For HDR: duoshine screen on"
	fi
	# DuoShine 1.0.0 kept one password for its settings page, in a file, and its hash beside the paired devices. Now every
	# start makes a new one, in memory only (`duoshine web`). The devices stay paired.
	rm -f "$config/local.json"
	python3 - "$config/sunshine/sunshine_state.json" <<-'PY'
		import json, os, sys
		path = sys.argv[1]
		try: state = json.load(open(path))
		except (OSError, ValueError): state = {}
		if any([state.pop(word, None) for word in ("username", "salt", "password")]):
		    os.umask(0o077)
		    with open(path + ".new", "w") as file: json.dump(state, file, indent=4)
		    os.replace(path + ".new", path)
	PY
	systemctl --user daemon-reload
	systemctl --user enable --quiet duoshine.service
	systemctl --user restart duoshine.service

	if [[ -d $HOME/homebrew/plugins ]]; then
		echo; echo "Decky is here. For the DuoShine panel in Quick Access: Decky's settings, Developer, Install Plugin from ZIP File,"
		echo "then choose $to/share/DuoShine-decky.zip"
	fi
	echo; echo "DuoShine $(cat "$to/share/VERSION") is running, and will be at every start. Open DuoLight on your iPhone Duo or iPad: this PC should be there."
	echo "To pair:  duoshine pair 1234   (the PIN your device shows)"
	echo "Everything else:  ~/.local/bin/duoshine, or DuoShine in Desktop Mode's app menu"
}
main "$@"
