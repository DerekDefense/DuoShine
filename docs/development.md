# Development

What DuoShine is and how to use it: [README](../README.md) and [user guide](guide.md).

## Structure

Every change to Sunshine's own files is marked `duoshine` in a comment. `git diff v2026.516.143833 -- src` shows them all, once Sunshine's tags are fetched.

| Path | Contents |
| --- | --- |
| `src/duoshine.*` | the interface for clients: `/serverinfo` contains `<DuoShine>1</DuoShine>`, and on the port for paired devices, `GET /duoshine/background?appid=` hands over the wide picture behind a game, and `GET` and `POST /duoshine/stream` read and change the running stream (`width`, `height`, `fps`, `kilobits`, `protection`, `screen`, `peak`, `wireless`, `leaving`, and `codec` together with `bits`, `fullColour` and `hdr`). `can` lists what may be changed, and `refused` says what couldn't be done and why. `session` is the ping text that the client got for its picture, and finds the stream whatever address the client has now. With `"move": true`, picture and sound go for ten seconds to wherever this ping comes from at the address of the request: the client has changed its network. A client that adds `duoLeaves=1` to `/launch` and `/resume` says when it leaves for good, with `"leaving": true` (`leaves` in `can`) in a request that does nothing else. When its stream ends without that, it is only starting over, and the screen made for it waits 20 seconds rather than 2 (`duoshine::screen::kept_for()`). With `"wireless": true`, here or as `duoWireless=1` at `/launch` and `/resume`, each frame is sent more slowly (`duoshine::pace()`; `pace` in `can`). Once a client has changed the codec, the last two bytes of each frame's header say which one the frame is in (`duoshine::mark()`), so that its decoder can follow. `/api/duoshine` on the settings port gives the same to the panel and the command |
| `src/video.cpp`, `src/stream.cpp` | a running stream accepts a new configuration. Only the encoder is replaced, and the capture if needed. For the protection or the bitrate alone, it stays while it makes no more than is now allowed and at least 80% of it (`duoshine::renewal()`). PyroWave's encoder always stays then, and takes another limit for each frame. A codec that the PC knows it can't encode is refused, with that request's bitrate and screen. A new encoder counts, and is what `/duoshine/status` names, once it has sent a key frame. It is asked for one every 250 ms, and has a second (`duoshine::first_picture_t`). One that fails is tried again for 5 seconds, and then the stream ends. On Linux, VA-API is tried before Vulkan, unless only Vulkan can do HEVC with HDR. Frame numbers continue, so the client sees no loss |
| `src/platform/linux/vaapi.cpp`, `vulkan_encode.cpp` | VA-API encodes, and `vk::converter_t` writes each captured picture into its surface, imported as a DMA-BUF, on a queue that only computes. OpenGL has only the graphics queue, and without `CAP_SYS_NICE` no priority there, so it waits behind a demanding game. The CPU waits for each conversion, because the encoder's driver knows nothing of that queue. OpenGL remains for blank pictures and where Vulkan can't import the surface. The log says *pictures are converted by* |
| `src/pyrowave_encode.*`, `third-party/pyrowave` | PyroWave, video format 100. A frame is 8 bytes (width, height, HDR, 0; 16 bits each, little-endian) followed by one PyroWave packet |
| `src/platform/linux/gamescopegrab.cpp` | capture of Gaming Mode. Gamescope offers its output, not larger than requested, so DuoShine requests the size at which the game has exactly the right size, and crops the rest |
| `src/duoshine_screen.*` | the screen made for the device: taken before a game starts or is joined, and given back when the last client left, or a minute after it was lost. `<DuoScreen>` in `/serverinfo` says whether it can be had (`ready`), needs a restart of Gaming Mode (`restart`) or isn't allowed (`off`). `/launch` and `/resume` take `duoScreen=own` or `tv` and `duoPeak=`, the brightness of the client's screen in nits. `POST /duoshine/stream` takes both as `screen` and `peak` |
| `src/duoshine_trial.*` | `POST /duoshine/trial` for paired devices (`trial` and `clip` in `can`). `open` gives a UDP port and a token, the client's `hello` datagrams with that token, from the address that asked, say where test data goes, `step` sends bursts at one bitrate, paced as `videoBroadcastThread` paces a frame (a copy of its pacing), and an end packet says what was sent. No encryption and no error correction: `protection` only adds packets. It ends after a second without a hello, after three minutes, or when a stream starts |
| `src/duoshine_clip.*` | `action` `clip` of the same request: up to 64 frames from a picture drawn in memory, encoded with the encoder used for streams, or PyroWave. It runs beside the server's thread, for 20 seconds at most, and gives way to a stream and to the probing of encoders (`video::with_encoder()`) |
| `steamos/` | the package: installer, `duoshine` command, patch for Gamescope and what starts it |
| `steamos/pictures/` | the test pictures. `draw.h` makes them as numbers, `pictures.cpp` shows them with Vulkan on Gamescope's display for games, where Gamescope's Vulkan layer offers HDR10. `make_font.py` writes the letters. `duoshine-pictures FONT --draw WIDTH HEIGHT PICTURE NITS [NUMBER [RATE]]` writes one to the standard output, to compare with what arrives. The panel makes the entry in Steam's library, because Gaming Mode only shows what Steam started |
| `src/duoshine_signature.*` | whether a release is signed by its maker, in the format of `ssh-keygen -Y sign` |
| `src/duoshine_update.*` | new versions: the daily look, the choices, and installing after a yes. `GET` and `POST /api/duoshine/update` for the settings page, the panel and the `duoshine` command |
| `decky/` | the panel in Gaming Mode |
| `windows/` | the virtual display on Windows |
| `scripts/duoshine/` | building and testing. The workflows only call these scripts. `make_icon.py` draws the icon in every form |
| `SUNSHINE.json` | the Sunshine version DuoShine is based on, and the security fixes brought over since |

## Test coverage

| What | Where |
| --- | --- |
| Pairing, game list, H.264 and HEVC | Linux container, software encoder |
| Size, frame rate, bitrate and error correction changed during a stream, without loss | container: 107 to 190 ms with X11, 11 ms on the device's screen, about 500 ms with a standard Gamescope |
| A device that goes over from one network interface to another during a stream, with and without another codec, one that leads nowhere, and two seconds without any | container, with a network namespace as the device: no frames lost while both ways are there, new pictures on the new one after 60 to 160 ms |
| Sending to a device on Wi-Fi, through a queue of 90 KB at 450 Mbit with PyroWave at 200 Mbps: a few dozen packets dropped at most and none lost, against thousands and hardly a frame without it | container, with a network namespace as the device. Not yet over real Wi-Fi |
| The SteamOS package on current Arch Linux with Gamescope 3.17.4: pairing, playing, resizing, restoring | GitHub, on every change |
| Capture of Gamescope 3.16.20 and 3.17.3 with a 4K output, pixel for pixel | container, software Vulkan driver, for which Gamescope needed a test-only change |
| HDR10 from the patched Gamescope: format and colours | container, with PyroWave and an SDR program |
| The conversion for VA-API: 8 and 10 bits, SDR and HDR, cropped and with bars, compared with the sums | virtual machine, software Vulkan driver, with a buffer in place of VA-API's surface: `scripts/duoshine/try_converter.sh`. Not with a VA-API encoder, which needs a real graphics card |
| The test pictures: five of them at 4K, and the six for sharpness, motion and delay at 720p, with HDR, compared pixel for pixel with Gamescope's output. Going over to the device's screen and back. Gamescope's times, at 60 Hz. *Full colour* was worked out with its colour shared as in 4:2:2 and 4:2:0 | container, software Vulkan driver, for which Gamescope needed a test-only change. A controller: virtual machine. The panel's button: with a stand-in for Steam |
| PyroWave: 4:4:4 and 4:2:0, 10 bits, HDR and SDR | container, frames read from memory |
| 200 folds in a session with HEVC, 80 each with PyroWave and on the device's screen | container; 40 on GitHub, on every change |
| `duoshine screen`: switching, falling back, undoing, Desktop Mode | container and GitHub, with SteamOS's own session files. Gamescope, Steam and the login screen are stand-ins |
| Restoring sizes after DuoShine was stopped during a game | container |
| The device's screen: taken when it connects, folded, given back when it leaves, a minute after it was lost, and when DuoShine stops | GitHub, on every change. With HDR: container, with PyroWave |
| The TV, dark while the device plays and back afterwards, also when it is unplugged or plugged in meanwhile | virtual machine, on Linux's virtual screen driver |
| A controller from the device | GitHub, on every change |
| Updating from 1.0.0, installing, pairing, uninstalling | GitHub, on every change |
| Finding a new version, updating to it after a yes, putting the old one back if the new one doesn't start | GitHub, on every change, with a pretend release that is signed for the test |
| Network traffic | GitHub, on every change |
| The network test up to 2,400 Mbps and its limits, test clips with H.264, HEVC and PyroWave, and a stream that starts during either | container, on the loopback, software encoders. Not yet over a real network or with a graphics card's encoder |
| Sunshine's own tests | GitHub, on every change. Those that need a mouse or a graphics card are skipped |
| Windows: installing with and without Sunshine, updating from 1.0.1, updating itself, name and icon, keeping settings, uninstalling, returning to Sunshine | GitHub's Windows Server 2025, silent installation |

**Not covered automatically, but in daily use** on one PC with SteamOS 3.10 and a Radeon RX 9000 card: the graphics card's encoders, capture through DMA-BUF, PyroWave at up to 800 Mbps, controllers, waking the PC, and the panel inside Steam.

**Not covered:** other graphics cards, a controller's rumble, lights and motion, the icon beside the clock on Windows, and streaming from Windows.

## Building

- **SteamOS:** `scripts/duoshine/build_steamos.sh OUT` on Ubuntu 24.04. `.github/workflows/steamos.yml` lists the packages it needs. Ubuntu 24.04 is used because its C library is older than SteamOS's.
- **Windows and other systems:** as [Sunshine](building.md).
- **Tests:**

  ```bash
  cmake -B build-tests -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTS=ON -DBUILD_DOCS=OFF -DSUNSHINE_ENABLE_CUDA=OFF -DSUNSHINE_ENABLE_TRAY=OFF
  ninja -C build-tests test_sunshine
  cd build-tests/tests && ./test_sunshine
  ```

## Workflows

| Workflow | What it does |
| --- | --- |
| *SteamOS* | builds the package and the patched Gamescope, runs all tests, and records the network traffic. It fails if DuoShine contacts anything but the client and the local network's discovery |
| *Windows* | builds, installs and uninstalls |
| *Release* | runs both, then prepares a release as a draft. Started by hand. For a prerelease, *quick* leaves out all trials except installing and updating on SteamOS, and *screen* adds the one for the device's screen to those |
| *Published* | installs, updates and uninstalls the published release as described in the README, and verifies its signatures. Runs after every release |
| *Sunshine* | compares `SUNSHINE.json` with Sunshine's security advisories every day, and opens an issue if a fix is missing |

Pushing to `main` doesn't change what users install. Actions are pinned to commits.

## Publishing a release

1. Update [CHANGELOG.md](../CHANGELOG.md).
2. Run *Actions, Release* on `main`, with the new number and a short summary. A number such as `1.0.1-beta.1` makes a prerelease.

The workflow builds everything from scratch and runs all tests. For a prerelease that changes little, *quick* runs only the one for installing and updating, and *screen* adds the one for the device's screen. It writes the version and checksum into `steamos/install.sh`, lists all files in `checksums.txt`, has GitHub attest them, and puts them into a draft that only the repository's owner sees. The filled-in installer also gets a commit of its own with the version's tag, because DuoShine 1.1.0 and older look for it there.

3. Open [DuoSign](https://github.com/DerekDefense/DuoLoader/blob/main/docs/development.md#publishing-a-release), which is part of DuoLoader, on the Mac that has the key. It shows the draft. Enter the release code, which is the beginning of the commit that was meant to be released, such as `1a2b3c4`. DuoSign checks GitHub's proof that every file was built from that commit. Then **Sign and Publish** signs `checksums.txt` and publishes the draft.

Only sign a release that you expect, with a code that you know from elsewhere than its release page. Until it is published, a number can be prepared again. After that it is used up.

The key's public half is in `src_assets/common/assets/release-key.pub`, and is written in [Security](security.md#verifying-a-release). To change to another key, put both into the file, one to a line, and sign that release with the old one. If the key is lost, everyone has to install the next version by hand.

## Updating Sunshine

To bring over a single fix, apply it with `git show COMMIT -- src tests | patch -p1`, keep its author, name the original commit, run the tests, and add it to `SUNSHINE.json`. To take over a whole version:

```bash
git remote add sunshine https://github.com/LizardByte/Sunshine
git fetch sunshine --tags && git merge vYYYY.MMDD.HHMMSS
```

Then update `release` and `commit` in `SUNSHINE.json`, and remove the fixes that are now included.

These files of Sunshine were moved or removed. Keep them that way if a merge brings them back:

- its README is `docs/sunshine.md`;
- its workflows, issue forms and other automation in `.github`;
- `docker/`, `DOCKER_README.md`, `.dockerignore`, `crowdin.yml`, `.readthedocs.yaml`, `gh-pages-template/` and `docs/maintainers/`, which only concern LizardByte's own services.

The six security fixes of September 2026 differ from Sunshine's commits only in that they are adapted to the older code around them, and that control messages are also checked for their length before they are read (`control_message_fits` in `src/stream.cpp`). In Gaming Mode, the right to read screens is dropped at once, as it isn't needed there.

## Design decisions

- **Gaming Mode is asked, not replaced,** unless the player allows more. Games get the client's size through the same message Steam uses for its own resolution setting. That needs no special rights, and the TV keeps showing the game. The price is SDR.
- **A screen for the device is optional,** because it takes a patched Gamescope, on the TV too. Only Gamescope itself can change its screen while a game runs.
- **The patched Gamescope and PyroWave time themselves.** Every 20 seconds of a stream, each writes one line: Gamescope how long the drawing of a picture for the stream takes on the graphics card and how many layers it has, PyroWave what each of its steps takes. The first is in `gamescope-session`'s log, the other in DuoShine's, and `duoshine report` has both. They are the card's own clock, which also runs while another program is let in between.
- **The patched Gamescope keeps shared pictures on the graphics card.** Gamescope asks for memory that the processor can map, for every capture. On a card with memory of its own that is main memory, and each picture crosses PCIe twice: 33 MB each way at 4K. Only what is handed over as a DMA-BUF in RGB is changed. Pictures in ordinary memory and NV12, which Steam asks for, are as they were. They are still linear, because Gamescope offers no other layout. Read in Gamescope's and RADV's source; the trials have no graphics card and use ordinary memory.
- **A frame too large for its loss protection gets less of it.** A frame is split into at most 4 blocks of 255 packets. Above about 1,200 Mbps at 120 frames a second, a frame with 20% protection no longer fits, so it gets the largest percentage that does, down to none (`duoshine::protection_that_fits()`), and PyroWave's frames are kept small enough to fit at all (`duoshine::largest_frame()`).
- **It can't lock anyone out.** Every start of the patched Gamescope is on trial for a minute, and every change of the screen for ten seconds. If it ends in that time, the next start is SteamOS's own. Until it was ended in an orderly way once, switching the PC off by force counts as a failure too, because the TV may have stayed dark.
- **The brightness comes from the client.** Its screen is the one that shows the picture, so games find that figure in the made-up screen's EDID, and the client gets it back with the stream. With the TV's picture it is the TV's.
- **Libraries that SteamOS lacks** are in `spare/`, and are linked at every start only if they are missing. Using them in place of the system's kept the graphics driver from loading.
- **PyroWave is offered only if its library works** on the graphics card.
- **The password of the settings page** is generated by `duoshine run` and kept, with its hash, in `$XDG_RUNTIME_DIR/duoshine`, which is in memory and readable only by the user. Sunshine finds it through its setting `credentials_file`. A password changed in the settings page lasts until the next start.
- **Clients find the PC** through `steamos/duoshine-announce`, a small mDNS responder. Sunshine leaves this to Avahi, which runs on SteamOS but takes no announcements there. Where it takes them, the program ends at once (`scripts/duoshine/try_avahi.sh`).
- **Waking:** NetworkManager takes a network card down before the PC sleeps, unless its connection asks for *Wake on LAN*. `steamos/duoshine-wake` sets that, with NetworkManager's own command, and only where it needs no password (`scripts/duoshine/try_wake.sh`). Whether a PC then wakes can only be seen on a PC.
- **Output meant for sharing** goes through `steamos/duoshine-filter`, which removes names and addresses.
- **HDR capture of the TV was removed.** It needed far-reaching rights on the PC.

## Known issues

- **Gamescope can end when a capture ends or changes its size,** and Gaming Mode with it. Gamescope allocates and frees the buffers of a capture in different threads, without a lock. DuoShine pauses a capture before it ends it, and tries encoders only once in Gaming Mode. *SteamOS*, started by hand with *measure*, counts how often it happens with an unpatched Gamescope:

  | DuoShine | Games | Folds | Captures | Gamescope ended | DuoShine ended |
  | --- | --- | --- | --- | --- | --- |
  | before the change | 60 | 138 | 343 | 35 | 21 |
  | now | 60 | 360 | 968 | 0 | 0 |

  Gamescope's own reaction to a new size remains as a possible cause. The patched Gamescope has a lock.
- **DuoShine rarely ends in the first second,** in 1 of 120 first starts of version 1.0.0 and in none of 120 of 1.0.1 (run 51852560282). A thread accesses invalid memory while the main thread is still initialising. The cause isn't known. Virtual controllers are created at about that time.
- **DuoShine doesn't start without PipeWire.** SteamOS always has it. Checking the result of `pw_thread_loop_new` in `src/platform/linux/pipewire.cpp` would fix it.
- **Audio:** Sunshine uses PulseAudio's connection from two threads without its lock, which could end or freeze it as a game ended. DuoShine adds the lock (`lock_t` in `src/platform/linux/audio.cpp`).
- **Windows:** DuoShine uses Sunshine's installer, with its folder, service, firewall rules and registry key, so that each replaces the other's program and keeps the settings. Four issues come from it:
  - Installed over an `.msi` version of Sunshine, the `.exe` leaves the old program in place without an error. Sunshine has to be uninstalled first.
  - `update-path.bat remove` turns a `\` at the end of PATH into `"`.
  - Installed over Sunshine, it says "DuoShine is already installed" and offers to uninstall the old version. That is Sunshine.
  - Uninstalled silently, the folder stays, with `config` in it.
- **Gamescope of Ubuntu 26.04** hangs with PipeWire 1.6 when it is captured. Valve has fixed this since.
