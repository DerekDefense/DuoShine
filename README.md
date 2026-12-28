<p align="center"><img src="docs/images/duoshine-icon.png" width="112" alt=""></p>
<h1 align="center">DuoShine</h1>
<p align="center">Stream your PC games from SteamOS and Windows to iPhone Duo, iPad Pro and every Moonlight client.</p>
<p align="center">
  <a href="https://github.com/DerekDefense/DuoShine/releases/latest"><img src="https://img.shields.io/github/v/release/DerekDefense/DuoShine" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/platform-SteamOS%20%7C%20Windows-blue" alt="Platforms: SteamOS and Windows">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-GPL--3.0-blue" alt="Licence: GPL-3.0"></a>
</p>

![The same game on an iPhone Duo, folded and unfolded, and on an iPad Pro, each at its exact size](docs/images/duoshine-shapes.jpg)

DuoShine is a modified version of [Sunshine](https://github.com/LizardByte/Sunshine), the game streaming server for Moonlight. It is made for SteamOS's Gaming Mode and for [DuoLight](https://github.com/DerekDefense/DuoLight), a client for iPhone Duo and iPad Pro, and works with all Moonlight clients.

<sub>Illustration with DuoLight's sample scene.</sub>

## Features

What DuoShine adds to Sunshine:

- **Games in the shape of your device.** In Gaming Mode, games are drawn at the exact size of the device's screen, also when it is folded or unfolded during a game.
- **Settings that change while you play.** Size, frame rate, bitrate, codec, HDR and 4:4:4 change without reconnecting. The game also goes on when the device is plugged into a network cable or unplugged.
- **A screen made for your device.** If you allow it, DuoLight changes Gaming Mode to a screen with your device's size, speed, HDR and brightness while you play, and the TV has it again when you leave. The game goes on all the while.
- **[PyroWave](https://github.com/Themaister/pyrowave),** a codec with very low delay at high bitrates, and 4:4:4 colour on graphics cards whose encoders don't offer it.
- **A panel in Gaming Mode** for pairing, status and quick settings, with [Decky Loader](https://decky.xyz).
- **Updates with one click.** DuoShine tells you about a new version, and [installs it](docs/guide.md#updating) after you say yes.

| | SteamOS | Windows |
| --- | --- | --- |
| Everything Sunshine does on this system | ✓ | ✓ |
| Settings that change while you play | ✓ | ✓ |
| Games in the shape of your device | ✓ | with a [virtual display](docs/guide.md#a-screen-in-the-shape-of-your-device) |
| PyroWave | ✓ | |
| Panel in Gaming Mode | ✓ | |

### The panel in Gaming Mode

<p>
  <img src="docs/images/duoshine-panel-playing.png" width="250" alt="The panel while playing: size, frame rate, codec and switches">
  <img src="docs/images/duoshine-panel-pairing.png" width="250" alt="The panel while pairing: the device that asks, and a keypad for its PIN">
</p>

<sub>Preview of the panel. Its look inside Steam may differ slightly.</sub>

## Project status

DuoShine is in daily use on SteamOS 3.10 with a Radeon RX 9000 graphics card, and is tested automatically on virtual machines and containers. **On Windows, only installing and removing has been tested,** and no physical Windows PC yet. [Development](docs/development.md#test-coverage) lists what is covered. Reports are welcome.

## Installation

### SteamOS

In Desktop Mode, open Konsole:

```bash
curl -fsSL https://github.com/DerekDefense/DuoShine/releases/latest/download/install.sh | bash
```

DuoShine is installed in your home folder and needs no password. It starts with the PC and runs beside Gaming Mode. If Sunshine is already running, [turn it off first](docs/guide.md#switching-from-sunshine).

### Windows

If you have Sunshine, read [Switching from Sunshine](docs/guide.md#switching-from-sunshine) first. Then download `duoshine-windows-installer.exe` from the [latest release](https://github.com/DerekDefense/DuoShine/releases/latest) and run it. The installer isn't signed, so Windows shows a warning. DuoShine uses Sunshine's folder and service.

## Getting started

1. Open DuoLight or another Moonlight client on a device in the same network. The PC appears by itself.
2. Choose the PC. The device shows four digits.
3. Enter them on the PC:
   - **SteamOS:** in DuoShine's panel, or in Konsole with `duoshine pair 1234`
   - **Windows:** at https://localhost:47990, under *PIN*

The [user guide](docs/guide.md) covers the panel, HDR, all commands, updating and uninstalling.

## Documentation

- [User guide](docs/guide.md)
- [Security and privacy](docs/security.md)
- [Development](docs/development.md) and [contributing](CONTRIBUTING.md)
- [Changelog](CHANGELOG.md)
- [Sunshine's documentation](docs/README.md#sunshines-documentation), for all other settings

## Relationship to Sunshine

DuoShine is an independent project. It is not affiliated with or endorsed by LizardByte or the Moonlight project. Please report its problems [here](https://github.com/DerekDefense/DuoShine/issues), not to LizardByte.

It is based on Sunshine v2026.516.143833, modified since 24 December 2026, and keeps Sunshine's full history. Later security fixes are brought over, and an automatic check looks for new ones every day. For other systems, use [Sunshine](https://github.com/LizardByte/Sunshine) itself.

## Licence

DuoShine is free software under the [GNU General Public License, version 3](LICENSE), like Sunshine. It comes without any warranty.

Sunshine is made by LizardByte and its contributors. The other software DuoShine includes, its licences and the changes made to it are listed in [Third-party software](THIRD-PARTY.md).
