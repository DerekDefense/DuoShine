# DuoShine from the inside

For whoever carries on. What it is and how to use it: [README](../README.md). What was asked for: [DuoLight's brief](https://github.com/DerekDefense/DuoLight/blob/main/BRIEF.md).

## What was seen working, and where

| What | Where |
| --- | --- |
| Playing, pairing, game list, HEVC and H.264 | Linux container, software encoder |
| Size, speed, bitrate and protection changed during a stream, nothing lost | container: 107 to 190 ms with X11, 11 ms on Gaming Mode's own screen, about half a second on a stock Gamescope |
| The package as it is published, started on the newest Arch Linux with a real Gamescope 3.17.4: pairing, playing, a size change in the middle, everything put back | GitHub, on every change (`steamos.yml`) |
| Capture of a real Gamescope 3.16.20 and 3.17.3 with a 4K output: the game gets 1336 × 940, arrives pixel for pixel, sizes are given back afterwards | container. Gamescope ran on a software Vulkan driver, which took a test-only change to it |
| HDR10 from the patched Gamescope: format, colours (a pure Rec. 709 red arrived as that, at 111, 12.5 and 3 nits) | container, through PyroWave, with an SDR program as the game |
| PyroWave: 4:4:4 and 4:2:0, 10 bits, HDR and SDR | container, pictures read from memory |
| 200 folds in one game with HEVC, 80 each with PyroWave and on the own HDR screen: a new picture every time, nothing lost | container, real Gamescope; 40 on GitHub on every change |
| `duoshine screen`: taking over, falling back when Gamescope hangs, breaks or keeps ending, undoing, Desktop Mode, a PC that doesn't log in by itself, DuoShine deleted meanwhile | container, and GitHub on every change with SteamOS's newest files: `try_session.sh`, with SteamOS's own session files unchanged under a real systemd. Gamescope, Steam and the login screen are stand-ins |
| DuoShine killed in the middle of a game: Steam and games get their sizes back at its next start | container, real Gamescope |
| A mouse and a click from the device reach the game through the own Gamescope, and a controller appears as a PlayStation 5 one | GitHub, on every change (`steamos.yml`), with real virtual devices |
| `duoshine-games` | container, on a made-up Steam folder |
| Updating the published 1.0.0 with its pairings kept, installing afresh, pairing, `duoshine web`, uninstalling with each answer | GitHub, on every change: `try_install.sh`, with a real systemd and DuoLight's probe |
| The Decky panel | builds. Never opened in Steam |
| Windows: installing, over Sunshine 2026.516.143833 and without it, keeping its settings and password, uninstalling, going back | GitHub's Windows Server 2025, on every change there: `try_windows.ps1`. Silently, without a graphics card or a driver, and nothing was played |

Not seen anywhere yet: a real SteamOS, the encoders of a real card, pictures handed over on the card (DMA-BUF) for VA-API, Vulkan or PyroWave, a game that draws in HDR itself, a controller's rumble, lights and motion, playing on Windows, a real Windows PC.

## What is where

Everything DuoShine changes in Sunshine's files is marked `duoshine` in a comment. `git diff v2026.516.143833 -- src` shows all of it.

- `src/duoshine.*`: what DuoLight can ask. `/serverinfo` has `<DuoShine>1</DuoShine>`; `GET` and `POST /duoshine/stream` on the port for paired devices read and change the running stream (`width`, `height`, `fps`, `kilobits`, `protection`; `hdr` is told). `/api/duoshine` on the settings port says the same to the panel and the command.
- `src/video.cpp`, `src/stream.cpp`: a running stream takes a new configuration. Only the encoder is made again, and the capture if the speed or a followed size changed. Frame numbers carry on, so the device sees no loss.
- `src/pyrowave_encode.*`, `third-party/pyrowave`: video format 100. One frame is 8 bytes (width, height, HDR, 0; 16 bits each, little-endian) and one PyroWave packet.
- `src/platform/linux/gamescopegrab.cpp`: Gaming Mode. Gamescope offers its output, no larger than asked for, so DuoShine asks for the size at which the game in it is exactly right, and cuts off the rest.
- `steamos/`: the package, `install.sh`, the `duoshine` command, the own screen, the Gamescope patch. `decky/`: the panel. `windows/`: the screen on Windows.
- The settings page's password: `duoshine run` makes a new one at every start and keeps it, with the hash Sunshine checks it against, in `$XDG_RUNTIME_DIR/duoshine`, which is memory and readable only by the owner. Sunshine is told where through its own setting `credentials_file`. Its state file then holds only the paired devices. A password changed in the settings page lasts until the next start.
- `steamos/duoshine-filter`: what `duoshine check` and `duoshine log` print goes through it. It takes out the home folder, the names of the account, the PC and paired devices, and IP and hardware addresses. Whatever else is to be shown to others belongs through it too.
- SteamOS's session, for the own screen: `gamescope-session.service` refuses to be restarted by hand and gives Gamescope five seconds, so `duoshine screen` ends `gamescope-session.target` and the login screen starts anew. SteamOS counts sessions shorter than a minute and sets Steam up afresh after three, so none is ended sooner than that.
- `scripts/duoshine/`: how it is built and tried. The workflows only call these.

## To know before changing something

- The package is built on Ubuntu 24.04 because its C library is older than SteamOS's. Libraries that SteamOS lacks go along in `spare/` and are linked at every start only if they are still missing. Using ours in place of the system's kept the graphics driver from loading.
- **Pushing to `main` changes nothing that people install.** `steamos.yml` builds the own Gamescope and the package, runs Sunshine's tests, plays, folds and records the traffic. `windows.yml` builds, installs and removes. `release.yml` is started by hand with a new number; see [Publishing](#publishing).
- The old release "latest" holds the files of 1.0.0 since 25 December 2026, so that no old link leads to an old version, and won't follow later ones. Nothing uses "parts" any more; it can be deleted.
- `steamos.yml` fetches DuoLight's probe from the branch it was developed on. Change the branch there when that is merged.
- Gamescope only paints for others when something moves, and changes its size then. The capture allows for that. PipeWire's buffers in memory have to be accepted as `MemFd` too.
- **A capture can end an ordinary Gamescope,** and Gaming Mode with it, though not with today's DuoShine as far as anyone has seen. Gamescope fetches the buffers for a capture on one thread and throws them away on another, without a lock. It died in two of five early trials on GitHub (runs 51709962178 and 51722000948), always as DuoShine let go of a capture or changed its size. Since then DuoShine pauses a capture before it lets go, and tries encoders only once in Gaming Mode. `steamos.yml`, started by hand with *measure*, starts, folds and leaves over and over, with a Gamescope that has no lock, as SteamOS's has none:

  | DuoShine | Games | Folds | Captures | Gamescope ended | DuoShine ended |
  | --- | --- | --- | --- | --- | --- |
  | before (f166dff) | 60 | 138 | 343 | 35 times | 21 times |
  | today | 60 | 360 | 968 | never | never |

  (The version before was measured once, in run 51742690485. It isn't any more: the owner wants no trials that set out to end something, and the program that did only that is gone too.) So the pause is what mattered. It is not ruled out: what is left is Gamescope's own change to a new size, which every program that asks for a size causes. A small program that did only that, 1,200 times on GitHub and 1,200 times in the container, didn't end it either. DuoShine's own Gamescope has a lock.
- **At the end of a game DuoShine could end itself or stand still for ten seconds,** which then ended it too ("Waiting for audio to end...", "Hang detected!"). Sunshine asks PulseAudio's library for things from one thread while another serves the connection, without the lock that library asks for. Seen first under `strace`, which only made it likelier: without it, PulseAudio's own check stopped the program. The connection now has its lock (`lock_t` in `src/platform/linux/audio.cpp`), and nobody waits any more for a sound server that is gone. In a container with PulseAudio, 2 of 4 sessions ended badly before, and none of 24 since, half of them under `strace`. Sunshine's newest version still has it on the day this was written.
- DuoShine itself ended after a few folds in a row, because one picture of the old size could reach the encoder made for the new one. Leftovers are now always cleared, and the encoder checks. Every trial folds 40 times.
- **Very rarely DuoShine ends itself in the first second,** before it looks for an encoder, and its service starts it again five seconds later. Seen in December 2026 in the traffic trial, then in 1 of 120 first starts done as 1.0.0 does them and in none of 120 done as now (run 51852560282), so it is older than that change. One of its own threads touches memory it shouldn't while the main one is still setting something up. The cause isn't found; pretend controllers are made about then, which would be the place to look.
- **DuoShine doesn't start on a PC without PipeWire:** it ends while looking for a picture, over and over (seen with 1.0.0 on GitHub's bare Ubuntu). SteamOS always has PipeWire, so nothing was changed for it. Two lines that notice an empty `pw_thread_loop_new` in `src/platform/linux/pipewire.cpp` would do.
- **On Windows DuoShine is Sunshine's installer,** with its folder, service, firewall rules and name. What the trial found is all Sunshine's own, and was left as it is:
  - Over an `.msi` Sunshine, the `.exe` leaves the running program in place, ends without an error, and both are in the list of apps. Uninstalling one takes the service from the other. Sunshine's guide says to uninstall first when changing the kind of installer, and so does the README.
  - `update-path.bat remove` hands PATH to `reg add` in quotes. If it then ends in `\`, the last character becomes `"`, and every later `add` fails with "Invalid syntax". The official uninstaller does it too.
  - Uninstalled silently, the folder stays with `config` in it, and nothing else: no service, no firewall rule. No installer brings a driver by itself; the one for controllers (ViGEmBus) is offered in the settings page.
- Ubuntu 26.04's Gamescope hangs with its own PipeWire 1.6 as soon as someone captures (fixed by Valve since).

## Publishing

Actions, *Release*, *Run workflow*, on `main`, with a new number and a sentence on what is new. Or `gh workflow run release.yml -f version=1.0.1 -f changes="…"`. It builds everything from nothing, runs every trial, and only then:

1. has GitHub sign which commit and workflow the files came from (`gh attestation verify FILE --repo DerekDefense/DuoShine`),
2. writes the version and the package's checksum into `steamos/install.sh` and the version into the README, in a commit with the tag `v1.0.1`,
3. makes the release from that tag, and moves `main` to it. If `main` is protected or has moved on, it says so: merge the tag into it.

`published.yml` then does what the README tells its reader, with what is really published: installs, updates, uninstalls, and checks the signatures. A number is used once. `duoshine update` asks GitHub for the newest release, fetches the installer that lies in the source under its tag, and that accepts only its own package. The installer on `main` is the one of the newest release too, but nothing sends anyone there. DuoLight's TRY-IT.md names the version as well; change it by hand.

Actions are pinned to commits. To move one on, read what changed and put in the new commit: `git ls-remote https://github.com/actions/checkout refs/tags/v7`.

## Whom it talks to

`scripts/duoshine/record_traffic.sh` puts a pretend gaming PC and a pretend device into containers with a way out to the internet and records everything the PC sends and receives, on every change. The answer is a table in the run's summary, and the run fails if anything goes elsewhere than to the device, the PC itself and the search on the local network. The numbers for the owner are in DuoLight's `docs/traffic.md`.

## Getting Sunshine's updates

`SUNSHINE.json` says which Sunshine is in DuoShine and which later security fixes were brought over on their own. Every day `sunshine.yml` compares it with the advisories Sunshine publishes, and opens an issue if one is missing. To bring over a single fix: `git show COMMIT -- src tests | patch -p1`, put right what doesn't fit, keep its author, name the commit, run its tests (below), and note it in `SUNSHINE.json`. To take a whole version:

```bash
git remote add sunshine https://github.com/LizardByte/Sunshine
git fetch sunshine --tags && git merge vYYYY.MMDD.HHMMSS
```

Then set `release` and `commit` in `SUNSHINE.json` and take out the fixes that are now in it. Its README lives on as `docs/sunshine.md`, and its workflows were removed. Leave them out if a merge brings them back.

Sunshine's own tests, with DuoShine's: `cmake -B build-tests -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTS=ON -DBUILD_DOCS=OFF -DSUNSHINE_ENABLE_CUDA=OFF -DSUNSHINE_ENABLE_TRAY=OFF && ninja -C build-tests test_sunshine && (cd build-tests/tests && ./test_sunshine)`. They run on every change, with a pretend screen and sound card; those that need a real mouse or graphics card are skipped there.

Compared with Sunshine's own commits, the six fixes of September 2026 differ only in this:

- They are fitted to the older code around them: other names for the mutexes, no FreeBSD, OpenSSL's checks as they were. `git show COMMIT` of both sides beside each other shows it.
- Control messages are also checked for their length before they are read (`control_message_fits` in `src/stream.cpp`), which Sunshine doesn't do. It only ever drops messages that are too short, and stays because it can't hurt.
- In Gaming Mode the right to read screens is let go at once, as it is never needed there. Since `duoshine extras hdr` is gone, DuoShine doesn't have it to begin with.
