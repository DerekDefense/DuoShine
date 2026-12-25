#!/bin/bash
# Installs or updates DuoShine on SteamOS, in the home folder only. No password, nothing outside your home, nothing in the
# way of Gaming Mode. `duoshine uninstall` takes it all away.
#   curl -fsSL https://raw.githubusercontent.com/DerekDefense/DuoShine/main/steamos/install.sh | bash
set -euo pipefail
: "${HOME:?}"
main() {
	local from=${1:-https://github.com/DerekDefense/DuoShine/releases/download/latest/duoshine-steamos.tar.gz}
	local to=$HOME/.local/share/duoshine config=$HOME/.config/duoshine
	[[ $EUID != 0 ]] || { echo "Please run this as your own user, without sudo."; exit 1; }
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
	echo "Fetching DuoShine…"
	if [[ -f $from ]]; then cp "$from" "$work/duoshine.tar.gz"; else
		curl -fL --progress-bar -o "$work/duoshine.tar.gz" "$from"
		curl -fsSL -o "$work/sum" "$from.sha256"
		(cd "$work" && echo "$(awk '{print $1}' sum)  duoshine.tar.gz" | sha256sum -c --quiet) || { echo "The download is damaged. Nothing was changed."; exit 1; }
	fi
	tar -xzf "$work/duoshine.tar.gz" -C "$work/files" 2>/dev/null || { echo "The package can't be read. Nothing was changed."; exit 1; }
	[[ -x $work/files/bin/sunshine && -x $work/files/bin/duoshine ]] || { echo "The package isn't complete. Nothing was changed."; exit 1; }

	systemctl --user stop duoshine.service 2>/dev/null || true
	mkdir -p "$to" "$config/sunshine" "$HOME/.config/systemd/user" "$HOME/.local/bin"
	chmod 700 "$config"
	local part
	for part in bin spare share; do # whole folders are swapped, so no file of an old version is left among the new
		[[ ! -d $to/$part ]] || rm -rf "${HOME:?}/.local/share/duoshine/${part:?}"
		mv "$work/files/$part" "$to/$part"
	done
	ln -sf "$to/bin/duoshine" "$HOME/.local/bin/duoshine"
	cp "$to/share/duoshine.service" "$HOME/.config/systemd/user/"

	if [[ ! -f $config/sunshine.conf ]]; then
		printf '%s\n' "sunshine_name = $(uname -n)" 'capture = gamescope' 'upnp = disabled' 'origin_web_ui_allowed = pc' >"$config/sunshine.conf"
	fi
	"$to/bin/duoshine" link
	# For the panel in Gaming Mode; `duoshine web` shows it. Written down only once DuoShine itself has taken it, so that a
	# second run mends what a first one couldn't finish.
	if [[ ! -f $config/local.json ]] || ! grep -q '"username"' "$config/sunshine/sunshine_state.json" 2>/dev/null; then
		local password said; password=$(python3 -c 'import secrets; print(secrets.token_urlsafe(18))')
		if ! said=$(cd "$to" && CONFIGURATION_DIRECTORY=$config LD_LIBRARY_PATH=$to/lib "$to/bin/sunshine" "$config/sunshine.conf" --creds duoshine "$password" 2>&1) ||
			! grep -q '"username"' "$config/sunshine/sunshine_state.json" 2>/dev/null; then
			echo "DuoShine is in place but doesn't start on this PC:"; tail -5 <<<"${said//"$password"/…}"
			echo "Nothing else was changed. \`duoshine uninstall\` takes it away again, and running this once more tries again."
			exit 1
		fi
		(umask 077; printf '{"user": "duoshine", "password": "%s"}\n' "$password" >"$config/local.json")
	fi
	systemctl --user daemon-reload
	systemctl --user enable duoshine.service
	systemctl --user restart duoshine.service

	if [[ -d $HOME/homebrew/plugins ]]; then
		echo; echo "Decky is here. For the DuoShine panel in Quick Access: Decky's settings, Developer, Install Plugin from ZIP File,"
		echo "then choose $to/share/DuoShine-decky.zip"
	fi
	echo; echo "DuoShine is running, and will be at every start. Open DuoLight on your iPhone Duo or iPad: this PC should be there."
	echo "To pair:  duoshine pair 1234   (the PIN your device shows)"
	echo "Everything else:  ~/.local/bin/duoshine"
}
main "$@"
