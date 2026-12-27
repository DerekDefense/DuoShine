#!/bin/bash
# Does what the README tells its reader, with what is really published: installs, updates, uninstalls, and checks GitHub's
# signature on every file. For a machine with a systemd user session, as an ordinary user, and GitHub's `gh`.   try_published.sh [PRERELEASE]
set -uo pipefail
cd "$(dirname "$0")/../.."
fails=0 at=$HOME/.local/share/duoshine config=$HOME/.config/duoshine unit=$HOME/.config/systemd/user/duoshine.service
export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)} PATH=$HOME/.local/bin:$PATH
check() { if eval "$2"; then echo "ok    $1"; else echo "WRONG $1"; fails=$((fails + 1)); fi; }
answers() { for _ in {1..60}; do curl -sk -o /dev/null https://127.0.0.1:47990 && return; sleep 0.5; done; return 1; }
update() { echo "$1" | script -qec 'duoshine update' /dev/null; } # as if someone sat in front of it

command=$(grep -m1 -E '^curl .*install\.sh \| bash$' README.md)
version=$(curl -fsS -o /dev/null -w '%{redirect_url}' "https://github.com/DerekDefense/DuoShine/releases/latest"); version=${version##*/tag/v}
if [[ -n ${1:-} ]]; then early=1 version=$1 command="curl -fsSL https://github.com/DerekDefense/DuoShine/releases/download/v$1/install.sh | bash"; else early=; fi
echo "== the README's own words: $command"
check "that installs the newest release, $version" '[[ $command == *"/releases/latest/download/"* || $command == *"/v$version/"* ]]'
bash -c "$command" | tail -5
check "it is version $version" '[[ $(duoshine version) == "$version" ]]'
check "its service runs" 'systemctl --user is-active --quiet duoshine.service'
check "it answers" answers
((fails == 0)) || { echo "-- what DuoShine and its service say"; systemctl --user --no-pager status duoshine.service | head -20; duoshine log 60 | cut -c1-200; ldd "$at/bin/sunshine" | grep "not found"; ls "$at/lib"; }
check "it calls itself $version" '[[ $(duoshine status) == *"\"version\":\"$version\""* ]]'
check "no program has a special right" '[[ -z $(getcap -r "$at" 2>/dev/null) ]]'
check "its own Gamescope came along" '[[ -x $at/gamescope/gamescope ]]'

echo "== duoshine update"
check "nothing is newer" '[[ $(update y) == *"There is nothing newer."* ]]'
duoshine stop; echo 0.9.0 >"$at/share/VERSION"; echo "# mine" >>"$config/sunshine.conf"
if [[ -n $early ]]; then # with DuoShine stopped, only releases are found. So the prerelease is named, as the panel does
	bash "$at/bin/duoshine-update" run "$version"; tail -3 "$config/sunshine/update.log"
else
check "from an older one it names both, and a no changes nothing" 'said=$(update n); [[ $said == *0.9.0*"$version"*"Nothing was changed."* && $(duoshine version) == 0.9.0 ]]'
update y | tail -4
fi
check "a yes installs $version" '[[ $(duoshine version) == "$version" ]]'
check "settings are kept" 'grep -q "# mine" "$config/sunshine.conf"'
check "it runs again" answers

echo "== duoshine uninstall"
duoshine uninstall
check "nothing is left" '[[ ! -e $at && ! -e $config && ! -e $unit && ! -e $HOME/.local/bin/duoshine && ! -e $HOME/.local/share/applications/duoshine.desktop ]]'
check "and nothing runs" '! systemctl --user is-active --quiet duoshine.service && ! pgrep -f duoshine/bin/sunshine >/dev/null'

echo "== who made the files"
work=$(mktemp -d); trap 'rm -rf "${work:?}"' EXIT
for url in $(curl -fsSL -H "Authorization: Bearer ${GH_TOKEN:-}" "https://api.github.com/repos/DerekDefense/DuoShine/releases/tags/v$version" | sed -nE 's/.*"browser_download_url": "([^"]+)".*/\1/p'); do curl -fsSL -o "$work/${url##*/}" "$url"; done
if [[ -f $work/checksums.txt.sig ]]; then # from 1.2.0 on
	commit=$(sed -n 's/^# made from //p' "$work/checksums.txt"); sed -n 's/^ssh-ed25519 /DerekDefense &/p' src_assets/common/assets/release-key.pub >"$work.allowed"
	check "signed by its maker" 'ssh-keygen -Y verify -f "$work.allowed" -I DerekDefense -n duo-release -s "$work/checksums.txt.sig" <"$work/checksums.txt"'
	check "every file is the one on the list" '(cd "$work" && grep -v "^#" checksums.txt | sha256sum -c --strict)'
else commit=$(gh api "repos/DerekDefense/DuoShine/commits/v$version" --jq '.parents[0].sha'); fi
# With the same questions that DuoSign asks before it signs
built() { gh attestation verify "$1" --repo DerekDefense/DuoShine --signer-workflow DerekDefense/DuoShine/.github/workflows/release.yml --source-ref refs/heads/main --source-digest "$2" --deny-self-hosted-runners; }
for file in "$work"/*; do
	[[ $file == *.sig ]] || check "${file##*/}: built by GitHub from ${commit:0:7}" 'built "$file" "$commit" >"$work.said" 2>&1 || { cat "$work.said"; false; }'
done
check "another source is refused" '! built "$work/duoshine-steamos.tar.gz" 0123456789abcdef0123456789abcdef01234567 >/dev/null 2>&1'
echo "changed" >>"$work/duoshine-steamos.tar.gz"
check "a changed file is refused" '! gh attestation verify "$work/duoshine-steamos.tar.gz" --repo DerekDefense/DuoShine >/dev/null 2>&1'
echo "$fails wrong"; exit $((fails > 0))
