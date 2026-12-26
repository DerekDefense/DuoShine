# Changelog

Changes in Sunshine itself are in [Sunshine's releases](https://github.com/LizardByte/Sunshine/releases).

## 1.0.2 (26 December 2026)

- **Windows:** DuoShine has its own icon and name in the installer, the start menu, the list of installed apps, beside the clock and on the settings page. Its folder and service are still called Sunshine, so settings and paired devices are kept.
- **SteamOS:** Desktop Mode's app menu has an entry for DuoShine, which opens its settings page and shows the name and password for it (`duoshine open`).
- Reworked the documentation, and added forms for reporting problems.

## 1.0.1 (25 December 2026)

- The password of the settings page is generated at every start and no longer stored on disk. Devices stay paired.
- `duoshine check` and `duoshine log` remove the names of the account, the PC and paired devices, and IP and hardware addresses. `duoshine log --unfiltered` shows the original.
- `duoshine screen on` and `off` ask before they restart Gaming Mode.
- `duoshine uninstall` offers to remove the optional DualSense rule.
- Installing, updating from Sunshine and uninstalling are tested on Windows.

## 1.0.0 (25 December 2026)

First release, based on Sunshine v2026.516.143833 with its security fixes of September 2026.
