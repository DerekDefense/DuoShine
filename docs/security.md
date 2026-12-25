# Security and privacy

DuoShine runs on a gaming PC and accepts connections from the network, so this page says what it is built from, whom it talks to, what it stores, and what has and hasn't been verified.

## What it is built from

DuoShine is [Sunshine](https://github.com/LizardByte/Sunshine) v2026.516.143833 with its full history, plus:

- the six security fixes Sunshine published in September 2026, each compared with Sunshine's own, with Sunshine's tests for them passing;
- [PyroWave](https://github.com/Themaister/pyrowave), and [Gamescope](https://github.com/ValveSoftware/gamescope) with [one change](../steamos/gamescope/own-screen.patch);
- current libraries from Ubuntu 24.04, for the SteamOS package.

A scheduled workflow looks every day for new security fixes in Sunshine. Changes to Sunshine's own files are marked `duoshine` in a comment.

## Network traffic

All traffic of a test PC was recorded, packet by packet, while DuoShine was idle, pairing, streaming and folding ([run 51857422921](https://github.com/DerekDefense/DuoShine/actions/runs/51857422921), version 1.0.1). It talked only to the device it was streaming to, and announced itself on the local network.

| With whom | Purpose | Sent | Received |
| --- | --- | --- | --- |
| the device | server information and pairing (47989) | 5.7 kB | 4.6 kB |
| the device | games, start, stop and changes, encrypted (47984) | 105.6 kB | 62.2 kB |
| the device | stream setup (48010) | 2.0 kB | 5.7 kB |
| the device | video (47998) | 20.0 MB | 1.4 kB |
| the device | audio (48000) | 3.5 MB | 1.4 kB |
| the device | control and controller input (47999) | 5.2 kB | 17.9 kB |
| the device | ICMP at the end of a game | 112 B | 2.8 kB |
| the local network | discovery, sent by the system's mDNS service (5353) | 1.2 kB | 0 |
| **anyone else** | | **nothing** | **nothing** |

It sent nothing during five idle minutes. No packet was lost in the recording. Every change to the program repeats this test (`scripts/duoshine/record_traffic.sh`). The recording doesn't cover Steam, SteamOS or Decky, which have traffic of their own, nor DuoShine on Windows.

The only connection to the internet is `duoshine update`, which asks GitHub for the newest version when you run it.

## What it stores

- **Pairings and settings** in `~/.config/duoshine`.
- **The password of the settings page** is generated at every start and kept in memory only. `duoshine web` shows it.
- **Reports:** `duoshine check` and `duoshine log` remove the names of the account, the PC and paired devices, the home folder, and IP and hardware addresses. Read a report before sharing it all the same.

## Installation on SteamOS

- Everything lives in the home folder and needs no administrator rights. The one exception is optional: `duoshine extras dualsense` adds a single udev rule and explains it first. `duoshine uninstall` offers to remove it.
- The installer names one exact version and its checksum, and refuses any other file. Nothing updates by itself.
- Releases are built by GitHub Actions from the tagged source and signed there. To verify a download with [GitHub's CLI](https://cli.github.com):

  ```bash
  gh attestation verify duoshine-steamos.tar.gz --repo DerekDefense/DuoShine
  ```

## Fixed issues

| Issue | Fixed in |
| --- | --- |
| Six security fixes from Sunshine, September 2026, were missing | 1.0.0 |
| `duoshine extras hdr` gave the program far-reaching rights on the PC. It was removed; `duoshine screen on` provides HDR without them | 1.0.0 |
| Two threads used the PulseAudio connection at the same time, which could end DuoShine as a game closed. Sunshine is affected as well | 1.0.0 |
| The password of the settings page was stored in a file readable by the user's account | 1.0.1 |
| `duoshine check` and `duoshine log` could contain names and addresses | 1.0.1 |
| `duoshine screen on` and `off` closed a running game without asking when used in a terminal | 1.0.1 |

## Known limits

- DuoShine has been tested in containers and virtual machines, not yet on SteamOS hardware, with a real graphics card, or on a physical Windows PC.
- It needs PipeWire, which SteamOS always has, and doesn't start without it.
- In rare cases, 1 of 120 starts in a test, it ends in the first second. Its service starts it again after five seconds.

## Reporting a problem

Please open an [issue](https://github.com/DerekDefense/DuoShine/issues). For a security problem, don't describe it in public: open an issue that only asks for a private contact.
