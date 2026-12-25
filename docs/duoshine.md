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
| The Decky panel | builds. Never opened in Steam |

Not seen anywhere yet: a real SteamOS, the encoders of a real card, pictures handed over on the card (DMA-BUF) for VA-API, Vulkan or PyroWave, a game that draws in HDR itself, a controller's rumble, lights and motion, Windows.

## What is where

Everything DuoShine changes in Sunshine's files is marked `duoshine` in a comment. `git diff v2026.516.143833 -- src` shows all of it.

- `src/duoshine.*`: what DuoLight can ask. `/serverinfo` has `<DuoShine>1</DuoShine>`; `GET` and `POST /duoshine/stream` on the port for paired devices read and change the running stream (`width`, `height`, `fps`, `kilobits`, `protection`; `hdr` is told). `/api/duoshine` on the settings port says the same to the panel and the command.
- `src/video.cpp`, `src/stream.cpp`: a running stream takes a new configuration. Only the encoder is made again, and the capture if the speed or a followed size changed. Frame numbers carry on, so the device sees no loss.
- `src/pyrowave_encode.*`, `third-party/pyrowave`: video format 100. One frame is 8 bytes (width, height, HDR, 0; 16 bits each, little-endian) and one PyroWave packet.
- `src/platform/linux/gamescopegrab.cpp`: Gaming Mode. Gamescope offers its output, no larger than asked for, so DuoShine asks for the size at which the game in it is exactly right, and cuts off the rest.
- `steamos/`: the package, `install.sh`, the `duoshine` command, the own screen, the Gamescope patch. `decky/`: the panel. `windows/`: the screen on Windows.
- SteamOS's session, for the own screen: `gamescope-session.service` refuses to be restarted by hand and gives Gamescope five seconds, so `duoshine screen` ends `gamescope-session.target` and the login screen starts anew. SteamOS counts sessions shorter than a minute and sets Steam up afresh after three, so none is ended sooner than that.
- `scripts/duoshine/`: how it is built and tried. The workflows only call these.

## To know before changing something

- The package is built on Ubuntu 24.04 because its C library is older than SteamOS's. Libraries that SteamOS lacks go along in `spare/` and are linked at every start only if they are still missing. Using ours in place of the system's kept the graphics driver from loading.
- Both workflows offer only what has passed its trials. `gamescope.yml` builds the own Gamescope when its patch changes, tries it with the DuoShine on offer, and leaves two that run without a graphics card in the release "parts": with the lock for the trial in `steamos.yml`, and without for `measure.yml`, which is started by hand.
- `steamos.yml` fetches DuoLight's probe from the branch it was developed on. Change the branch there when that is merged.
- Gamescope only paints for others when something moves, and changes its size then. The capture allows for that. PipeWire's buffers in memory have to be accepted as `MemFd` too.
- **A capture can end an ordinary Gamescope,** and Gaming Mode with it, though not with today's DuoShine as far as anyone has seen. Gamescope fetches the buffers for a capture on one thread and throws them away on another, without a lock. It died in two of five early trials on GitHub (runs 51709962178 and 51722000948), always as DuoShine let go of a capture or changed its size. Since then DuoShine pauses a capture before it lets go, and tries encoders only once in Gaming Mode. `measure.yml` starts, folds and leaves over and over, with a Gamescope that has no lock, as SteamOS's has none:

  | DuoShine | Games | Folds | Captures | Gamescope ended | DuoShine ended |
  | --- | --- | --- | --- | --- | --- |
  | before (f166dff) | 60 | 138 | 343 | 35 times | 21 times |
  | today | 60 | 360 | 968 | never | never |

  So the pause is what mattered. It is not ruled out: what is left is Gamescope's own change to a new size, which every program that asks for a size causes. A small program that did only that, 1,200 times on GitHub and 1,200 times in the container, didn't end it either. DuoShine's own Gamescope has a lock.
- DuoShine itself ended after a few folds in a row, because one picture of the old size could reach the encoder made for the new one. Leftovers are now always cleared, and the encoder checks. Every trial folds 40 times.
- Ubuntu 26.04's Gamescope hangs with its own PipeWire 1.6 as soon as someone captures (fixed by Valve since).

## Getting Sunshine's updates

`SUNSHINE.json` says which Sunshine is in DuoShine and which later security fixes were brought over on their own. Every day `sunshine.yml` compares it with the advisories Sunshine publishes, and opens an issue if one is missing. To bring over a single fix: `git show COMMIT -- src tests | patch -p1`, put right what doesn't fit, keep its author, name the commit, run its tests (below), and note it in `SUNSHINE.json`. To take a whole version:

```bash
git remote add sunshine https://github.com/LizardByte/Sunshine
git fetch sunshine --tags && git merge vYYYY.MMDD.HHMMSS
```

Then set `release` and `commit` in `SUNSHINE.json` and take out the fixes that are now in it. Its README lives on as `docs/sunshine.md`, and its workflows were removed. Leave them out if a merge brings them back.

Sunshine's own tests, with DuoShine's: `cmake -B build-tests -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTS=ON -DBUILD_DOCS=OFF -DSUNSHINE_ENABLE_CUDA=OFF -DSUNSHINE_ENABLE_TRAY=OFF && ninja -C build-tests test_sunshine && (cd build-tests/tests && ./test_sunshine)`. Without a desktop or the internet, those for sound, the pointer and downloads are skipped or fail.
