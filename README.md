# DuoShine

The PC half of [DuoLight](https://github.com/DerekDefense/DuoLight), which plays PC games on an iPhone Duo and an iPad Pro. DuoShine is a version of [Sunshine](docs/sunshine.md) and still works with every Moonlight app. For DuoLight it adds:

- **A screen that suits the device.** Games in SteamOS's Gaming Mode get a screen of exactly the device's shape, also when you fold or unfold it in the middle of a game.
- **Settings that change while you play.** Size, speed, bitrate and protection against loss, without starting the stream again.
- **HDR from Gaming Mode,** if you turn on its own screen.
- **PyroWave,** beside H.264, HEVC and AV1: far less delay for far more bitrate, and full 4:4:4 colour from cards that can't encode it otherwise, such as the Radeon 9070 XT.
- **A panel in Gaming Mode,** for pairing, status and quick settings.

> **How far it is.** It has been tried in a Linux container, against a real Gamescope running in software, never yet on a real SteamOS, a real graphics card or Windows. What was seen working, and what wasn't, is in [docs/duoshine.md](docs/duoshine.md).

## SteamOS

In Desktop Mode, open Konsole:

```bash
curl -fsSL https://raw.githubusercontent.com/DerekDefense/DuoShine/main/steamos/install.sh | bash
```

It asks for no password. Everything goes into your home folder (`~/.local/share/duoshine`, settings in `~/.config/duoshine`, one service in `~/.config/systemd/user`). It starts with the PC, next to Gaming Mode and never in its way.

**If you have Sunshine already,** only one of the two can run. The installer stops and says so if it finds one. Turn the old one off, and it can stay installed:

| Yours came as | Off | On again, after `duoshine stop` |
| --- | --- | --- |
| Flatpak (Discover) | quit it in its tray icon, and remove it from *System Settings, Autostart* if it is there | start it from the menu |
| a service | `systemctl --user disable --now sunshine` (newer ones: `app-dev.lizardbyte.app.Sunshine`) | the same with `enable` |
| a Decky plugin | its switch in Quick Access | the same switch |

Its settings and pairings stay as they are. DuoShine has its own, so your devices see it as another PC, once to be paired.

Then open DuoLight. The PC should be there. Choose it, and type the four digits it shows into the panel, or into Konsole:

```bash
duoshine pair 1234
```

If the terminal doesn't know `duoshine`, use `~/.local/bin/duoshine`.

| | |
| --- | --- |
| `duoshine status` | is it running, and what is streaming |
| `duoshine games off` | show only Gaming Mode on the device, not each game |
| `duoshine web` | name and password for all of Sunshine's settings at https://localhost:47990 |
| `duoshine check` | what this PC can do, in Desktop Mode also what it could the last time in Gaming Mode. Changes nothing, and has nothing private in it |
| `duoshine log` | the last messages |
| `duoshine stop` | off until `duoshine start` |
| `duoshine update` | the newest version |
| `duoshine uninstall` | takes all of it away again |

### The panel

With [Decky Loader](https://decky.xyz) installed, turn on Developer Mode in Decky's settings, then *Developer, Install Plugin from ZIP File*, and choose `~/.local/share/duoshine/share/DuoShine-decky.zip`. The panel only presses the buttons above for you. If Decky breaks after a SteamOS update, streaming carries on.

![The panel while playing, and while pairing](docs/images/duoshine-panel.jpg)

*Drawn in a browser with stand-ins for Steam's own buttons. It hasn't been seen inside Steam yet.*

### HDR, and a screen of its own

SteamOS gives Gaming Mode's picture to other programs in ordinary colour only, however good the TV is. So DuoShine brings its own copy of Gamescope, the program behind Gaming Mode, with a change that offers HDR:

```bash
duoshine screen on      # in Desktop Mode. Then return to Gaming Mode
```

Or use the switch in the panel, in Gaming Mode itself. Gaming Mode then runs on a screen that exists only for your device: its exact size and speed, with HDR. **The TV stays dark meanwhile, and a running game is closed.** Without it, streaming works from the TV as usual, in SDR. The way back is the switch, `duoshine screen off`, or restarting the PC.

Moving Gaming Mode means logging in anew, which SteamOS does by itself in a few seconds. Right after a start it waits until Steam has run for a minute, because SteamOS takes a Steam that ends sooner for a broken one.

This can't lock you out. The switch is kept in a folder that is emptied at every start of the PC. Every start of DuoShine's Gamescope is on trial for a minute, and if it ends sooner, the next login is SteamOS's own again; `duoshine screen` then says why. The same happens if it fails again and again later. SteamOS's own files are never touched.

### Optional extras, which need your password

`duoshine extras` lists them. Each says what it changes, asks, and can be undone.

- `duoshine extras dualsense` lets a DualSense be a DualSense for the PC's games: touchpad, motion, light and adaptive triggers. Without it, games see an ordinary controller with rumble.
- `duoshine extras hdr` is a second way to HDR, read straight from the TV. Try `duoshine screen on` first.

### Desktop Mode

What is above is for Gaming Mode. In Desktop Mode there is no Gamescope to take the picture from, and DuoShine says so. If you want that too, open `duoshine web`, *Configuration, Audio/Video*, and choose another way to capture. Gaming Mode is `gamescope`.

## Windows

1. Download the installer from the [newest build](https://github.com/DerekDefense/DuoShine/releases/tag/latest) and run it. Windows will say it doesn't know who made it, because it isn't signed. If you have Sunshine already, it takes its place and keeps its settings.
2. Open https://localhost:47990, choose a name and a password, and type DuoLight's four digits under *PIN*.
3. For a screen of the device's shape with HDR, run `duoshine-screen.ps1` from the `windows` folder [here](windows/duoshine-screen.ps1) in PowerShell as administrator:
   ```powershell
   powershell -ExecutionPolicy Bypass -File .\duoshine-screen.ps1
   ```
   It uses the free, signed [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver), asks before installing it, and `-Undo` puts your settings back.

PyroWave isn't offered on Windows yet.

## Choices you may wonder about

- **Gaming Mode is asked, not replaced.** Games are given the device's shape with the same message Steam uses for its own resolution setting, and the bars beside the game are cut off. That needs no rights and nothing installed, and the TV keeps showing the game. The price is SDR.
- **Gaming Mode could still end, very rarely, as a game starts or you fold.** SteamOS's Gamescope has a fault that any program taking its picture can touch. Early versions of DuoShine did, and Gaming Mode would have restarted and closed the game. Today's never did in 360 folds and 968 captures, but that isn't proof. If it happens to you, please run `duoshine check`; DuoShine's own screen doesn't have the fault.
- **Its own screen is a switch, not the standard,** because the TV goes dark. HDR is worth that to some and not to others.
- **PyroWave's library is loaded only if it works** on the card, and offered only then.
- **Pairing, certificates and encryption are Sunshine's,** untouched.

## Licence and credits

DuoShine is [Sunshine](https://github.com/LizardByte/Sunshine) by LizardByte and its contributors, with its full history, under the [GNU General Public License, version 3](LICENSE). It also contains [PyroWave](https://github.com/Themaister/pyrowave) by Hans-Kristian Arntzen (MIT) and, as a separate download, [Gamescope](https://github.com/ValveSoftware/gamescope) by Valve and contributors (BSD-2-Clause) with [this change](steamos/gamescope/own-screen.patch). The libraries that come along in the SteamOS package are Ubuntu's, listed with their licences in `share/libraries`.
