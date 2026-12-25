# A screen of its own, with HDR

`own-screen.patch` is DuoShine's change to [Gamescope](https://github.com/ValveSoftware/gamescope) at `7b1e43e0d713808195b561b1544a9c37ad6ad2a0` (BSD 2-Clause, as Gamescope itself). It lets a Gamescope without a real screen

- offer its picture to other programs in HDR10, with the colours it already uses for HDR screenshots,
- tell games that its screen has HDR (`DUOSHINE_HDR=1000`, in nits),
- change its size and speed while it runs (`gamescopectl duoshine_screen 2670x1878@120`).

It is only used after `duoshine screen on`. SteamOS's own Gamescope is never touched.
