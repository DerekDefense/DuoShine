# Third-party software

| Software | Version | Copyright | Licence | Use |
| --- | --- | --- | --- | --- |
| [Sunshine](https://github.com/LizardByte/Sunshine), **modified** | [v2026.516.143833](https://github.com/LizardByte/Sunshine/tree/v2026.516.143833) and later security fixes | LizardByte and contributors | [GPL-3.0](LICENSE) | the program itself |
| [Gamescope](https://github.com/ValveSoftware/gamescope), **modified** | [`7b1e43e0`](https://github.com/ValveSoftware/gamescope/tree/7b1e43e0d713808195b561b1544a9c37ad6ad2a0) | Valve Corporation and contributors | BSD-2-Clause | `duoshine screen`, SteamOS only |
| [PyroWave](https://github.com/Themaister/pyrowave) | [`a32b05e0`](https://github.com/Themaister/pyrowave/tree/a32b05e03d70826b19d4d11ff74fe166ed74371b) | Hans-Kristian Arntzen | [MIT](third-party/pyrowave/LICENSE) | video codec, SteamOS only |
| [DejaVu Sans](https://dejavu-fonts.github.io), letters turned into pictures | 2.37 | Bitstream, Inc. and the DejaVu contributors | [Bitstream Vera and public domain](steamos/pictures/font-licence.txt) | test pictures, SteamOS only |

Sunshine includes further software, in [`third-party`](third-party), each under its own licence.

**The SteamOS package** also contains libraries from Ubuntu 24.04. After installation, `~/.local/share/duoshine/share/libraries` lists each with its version, its Ubuntu source package and its licence. The licences of Sunshine, PyroWave and the font are in the `share` folder above it, Gamescope's is in `~/.local/share/duoshine/gamescope`.

**On Windows,** `duoshine-screen.ps1` can download the [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver). It asks first. The driver is not part of DuoShine.

## Changes

- **Sunshine:** modified since 24 December 2026. Changes to its files are marked `duoshine` in a comment, and `git diff v2026.516.143833 -- src` shows them all, once Sunshine's tags are fetched. [`SUNSHINE.json`](SUNSHINE.json) lists the security fixes brought over from later versions. DuoShine's icon takes the place of Sunshine's in the program, under the same file names. Files that only concern LizardByte's own website, translations, Docker images and automation were removed.
- **Gamescope:** modified in December 2026 by [`own-screen.patch`](steamos/gamescope/own-screen.patch), which adds HDR capture, the full size for Steam's own menus, and a screen made for the client that can take the TV's place while it runs. SteamOS's own Gamescope is not changed.

## Source code of releases

Each release is built from the commit named on its page. This repository contains the complete source of DuoShine, the patch for Gamescope and the scripts that build the packages. The sources of the other software are linked above, and those of the Ubuntu libraries are available from [Ubuntu](https://packages.ubuntu.com/noble/) under the source package names in the list.

## Trademarks

Steam, Steam Deck and SteamOS are trademarks of Valve Corporation. Windows is a trademark of Microsoft Corporation. PlayStation and DualSense are trademarks of Sony Interactive Entertainment. iPhone and iPad are trademarks of Apple Inc. DuoShine is not affiliated with any of them.
