# Security and privacy

DuoShine runs on a gaming PC and accepts connections from the network, so this page says what it is built from, whom it talks to, what it stores, and what has and hasn't been verified.

## What it is built from

DuoShine is [Sunshine](https://github.com/LizardByte/Sunshine) v2026.516.143833 with its full history, plus:

- the six security fixes Sunshine published in September 2026, each compared with Sunshine's own, with Sunshine's tests for them passing;
- [PyroWave](https://github.com/Themaister/pyrowave), and [Gamescope](https://github.com/ValveSoftware/gamescope) with [one change](../steamos/gamescope/own-screen.patch);
- current libraries from Ubuntu 24.04, for the SteamOS package.

A scheduled workflow looks every day for new security fixes in Sunshine. Changes to Sunshine's own files are marked `duoshine` in a comment.

## Network traffic

All traffic of a test PC was recorded, packet by packet, while DuoShine was idle, pairing, streaming and folding ([run 51949806777](https://github.com/DerekDefense/DuoShine/actions/runs/51949806777), version 1.1.0). It talked only to the device it was streaming to, announced itself on the local network, and asked GitHub once whether there is a new version.

| With whom | Purpose | Sent | Received |
| --- | --- | --- | --- |
| the device | server information and pairing (47989) | 5.7 kB | 4.6 kB |
| the device | games, start, stop and changes, encrypted (47984) | 105.6 kB | 62.4 kB |
| the device | stream setup (48010) | 2.0 kB | 5.7 kB |
| the device | video (47998) | 33.4 MB | 1.4 kB |
| the device | audio (48000) | 3.5 MB | 1.4 kB |
| the device | control and controller input (47999) | 5.5 kB | 19.0 kB |
| the device | ICMP at the end of a game | 112 B | 1.7 kB |
| the local network | discovery, sent by the system's mDNS service (5353) | 1.2 kB | 0 |
| `api.github.com` | the list of DuoShine's versions, encrypted (443) | 2.0 kB | 30.1 kB |
| **anyone else** | | **nothing** | **nothing** |

During five idle minutes it sent nothing but that one question to GitHub. No packet was lost in the recording. Every change to the program repeats this test (`scripts/duoshine/record_traffic.sh`). The recording doesn't cover Steam, SteamOS or Decky, which have traffic of their own, nor DuoShine on Windows.

From version 1.1.0, there is one connection to the internet:

| With whom | Purpose | When |
| --- | --- | --- |
| `api.github.com` | the list of DuoShine's versions | once a day, unless you turn it off, and when you check for updates |
| GitHub, where the files of a release are | the signature of a newer version | when there is one |
| the same | the new version | only after you said yes |

Only encrypted connections to GitHub's own addresses are possible for this. If DuoShine is sent on to any other, it stops. GitHub sees your network's address and that DuoShine asks, as with a browser. Nothing about the PC, your devices or your games is sent.

## Who signs

GitHub builds every release from the public source, and proves that with a signature of its own. The release then stays hidden until its maker has signed it too, on their own computer, with a key that has never been on GitHub. From version 1.2.0, DuoShine has the public half of that key built in, and neither offers nor installs a version without this signature. It says so instead.

Someone who got into the GitHub account could still publish a file there. DuoShine wouldn't install it, but a person could, by hand. So check a release that you download yourself. Version 1.1.0 doesn't check the maker's signature yet. It relies on the encrypted connection to GitHub and the checksum there.

The same key signs [DuoLight](https://github.com/DerekDefense/DuoLight) and [DuoLoader](https://github.com/DerekDefense/DuoLoader).

## Verifying a release

This applies from version 1.2.0. Download the file you want, `checksums.txt` and `checksums.txt.sig` from the release into one folder. In a terminal, in that folder:

```bash
echo 'DerekDefense ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIHJZagaoJl9LbKsp+0wJd/fQgw4AWiXMCn3V6ZIxzC58' >allowed
ssh-keygen -Y verify -f allowed -I DerekDefense -n duo-release -s checksums.txt.sig <checksums.txt
sha256sum -c --ignore-missing checksums.txt
```

The first answer has to be *Good "duo-release" signature for DerekDefense*, the second the file's name and *OK*. The first line of `checksums.txt` has to name `DerekDefense/DuoShine` and the version. On Windows, the first two commands work in the Command Prompt if you leave out the quotation marks. Then compare what `certutil -hashfile duoshine-windows-installer.exe SHA256` says with `checksums.txt`.

[GitHub's CLI](https://cli.github.com) also confirms that a file was built by GitHub from this source:

```bash
gh attestation verify duoshine-steamos.tar.gz --repo DerekDefense/DuoShine
```

## What it stores

- **Pairings and settings** in `~/.config/duoshine`.
- **The password of the settings page** is generated at every start and kept in memory only. `duoshine web` shows it.
- **Reports:** `duoshine check` and `duoshine log` remove the names of the account, the PC and paired devices, the home folder, and IP and hardware addresses. Read a report before sharing it all the same.

## Installation on SteamOS

- Everything lives in the home folder and needs no administrator rights, with two exceptions:
  - From version 1.3.1, DuoShine sets the wired connection to wait for a wake signal while the PC sleeps (`802-3-ethernet.wake-on-lan` in NetworkManager). It does so only where SteamOS allows it without a password, and only if nobody has set it before. Any device in your network can then wake the PC, which gives it no access. `duoshine wake off` and `duoshine uninstall` put it back.
  - `duoshine extras dualsense` is optional. It adds a single udev rule and explains it first. `duoshine uninstall` offers to remove it.
- The installer names one exact version and its checksum, and refuses any other file. If the new version doesn't start, the one before it is put back.
- Nothing is installed without your yes. A new version is fetched from its own release, with the installer that carries its checksum. The installer has to be on the list that [DuoShine's maker signed](#who-signs).

## Installation on Windows

- Windows doesn't know who made the installer, because that takes a certificate that is paid for, and warns about it. You can [verify it](#verifying-a-release) yourself. DuoShine runs as a service with administrator rights, as Sunshine does.
- To update, DuoShine downloads the installer into its own folder, which only administrators can change, compares it with the checksum that [DuoShine's maker signed](#who-signs), and starts it. Because the service has the rights already, Windows doesn't ask again.

## Fixed issues

| Issue | Fixed in |
| --- | --- |
| Six security fixes from Sunshine, September 2026, were missing | 1.0.0 |
| `duoshine extras hdr` gave the program far-reaching rights on the PC. It was removed; `duoshine screen on` provides HDR without them | 1.0.0 |
| Two threads used the PulseAudio connection at the same time, which could end DuoShine as a game closed. Sunshine is affected as well | 1.0.0 |
| The password of the settings page was stored in a file readable by the user's account | 1.0.1 |
| `duoshine check` and `duoshine log` could contain names and addresses | 1.0.1 |
| `duoshine screen on` and `off` closed a running game without asking when used in a terminal | 1.0.1 |
| An update was accepted from whoever could publish in this repository | 1.2.0 |

## Known limits

- DuoShine is in daily use on one SteamOS PC. Otherwise it has been tested in containers and virtual machines, and not yet on a physical Windows PC.
- It needs PipeWire, which SteamOS always has, and doesn't start without it.
- In rare cases, 1 of 120 starts in a test, it ends in the first second. Its service starts it again after five seconds.

## Reporting a problem

Please open an [issue](https://github.com/DerekDefense/DuoShine/issues). For a security problem, don't describe it in public: open an issue that only asks for a private contact.
