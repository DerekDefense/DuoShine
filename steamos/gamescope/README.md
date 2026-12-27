# A screen for the device, with HDR

`own-screen.patch` is DuoShine's change to [Gamescope](https://github.com/ValveSoftware/gamescope) at `7b1e43e0d713808195b561b1544a9c37ad6ad2a0` (BSD 2-Clause, as Gamescope itself). With it, Gamescope can

- draw for a made-up screen in place of the TV and go back to it, while a game runs:
  `gamescopectl duoshine_screen 2670x1878@120:1600` (width, height, frames, and nits if it has HDR) and `gamescopectl duoshine_screen tv`,
- tell games and Steam about that screen as about any other, with a description (EDID) of its size, speed, colours and brightness,
- give games that screen's shape whatever size Steam's resolution setting asks for, as Steam only knows the usual 16:9 sizes,
- offer its picture to other programs in HDR10, with the colours it already uses for HDR screenshots.

Without that command it does what it always does. `gamescope-on-own-screen` starts it in place of SteamOS's own, only after `duoshine screen on`, and leaves Gaming Mode to SteamOS's own again if it fails. SteamOS's files are never touched.
