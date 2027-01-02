# Changelog

Changes in Sunshine itself are in [Sunshine's releases](https://github.com/LizardByte/Sunshine/releases).

## 1.4.0-beta.20 (2 January 2027)

- **A report says what streaming costs the graphics card.** Every 20 seconds of a stream, DuoShine's own Gamescope notes how long it takes to draw the picture for it and how many layers that picture has, and PyroWave how long each of its steps takes. Nothing else changes.

## 1.4.0-beta.19 (2 January 2027)

- **SteamOS: streaming should take less from the game,** most of all at 4K. Gamescope kept the picture that it shares with DuoShine in the PC's main memory, so on a graphics card with memory of its own, every picture left the card and came back before it was encoded. With *Let DuoLight change the screen* on, where DuoShine's own Gamescope draws Gaming Mode, it now stays on the card, for every codec. How much faster a game gets depends on the PC. What Steam records or streams by itself is as before.

## 1.4.0-beta.18 (1 January 2027)

- **SteamOS: a test picture for full colour.** In *Full colour*, the word FULL stands out with 4:4:4, and the word HALVED with 4:2:0. It also tells 4:2:2. Look at it by HDMI first, as some TVs halve the colour themselves.
- Fixed: **the moving test pictures stuttered by themselves.** Every two seconds the program opened and closed each input device to look for controllers, and twice a second it wrote its figures between two pictures, which took longer than there is for one. Both now happen without holding up the picture.
- **Test pictures that stand still are shown at the full frame rate,** as a game's are. They were shown only twice a second, so the figures of a stream fell to almost nothing. *Delay* alone stays as it was, so that nothing stands in line before its light.
- A report says how long the test pictures' own work held them up.

## 1.4.0-beta.17 (1 January 2027)

- **SteamOS: test pictures for resolution, frame rate and delay.** *Edges and size* shows whether an edge is cut off or the picture is made larger or smaller on the way. *Moving detail* shows whether the codec has enough bitrate. *Smooth motion* compares the full frame rate with half and a quarter of it. In *Missed pictures*, a word flashes each time a picture was missed. *Delay* lights up at a press, to be filmed in slow motion.
- They also say how evenly this PC showed them, and how long it took from a press to the screen, so you can tell whether a stutter comes from the PC or from the way to the device. A report has it too.
- L1 and R1 go to the next group of test pictures: light, sharpness, motion.
- **Panel:** *Check for updates* is at the top, and becomes *Update to …* when there is a new version.
- **Panel:** after Decky has updated it, the new one shows at once. Before, one had to leave it and come back.
- **Panel:** *Open testufo.com* opens that website in Steam's browser.
- Version 0.7.0 of the panel for Decky.

## 1.4.0-beta.16 (31 December 2026)

- **SteamOS: test pictures.** *Open test pictures* in the panel shows six: black, dark steps, how bright the screen gets, bright steps, fine lines and smooth shades. They go the way of an HDR game, so the same picture can be compared on the device, on a TV beside it, and on the TV by HDMI. Steam keeps them as *DuoShine Test Pictures* in the library, under *Non-Steam*. A report has the size and the HDR they were shown with, and where the brightness was left. [More about them](docs/guide.md#test-pictures).
- **SteamOS: Steam's menus have the full size on a 4K screen.** With *Automatically Set Resolution* on, Steam asked for 1080p for its own menus and then named that as the screen's size. The size for games stays as you choose it.
- Version 0.6.0 of the panel for Decky. Decky asks whether to update it.

## 1.4.0-beta.15 (31 December 2026)

- Fixed: **more delay with H.264, HEVC and AV1 since beta.14, when a game keeps the graphics card busy.** Before VA-API encodes a picture, its colours have to be converted, and OpenGL did that behind the game's own work. Vulkan now does it beside the game, straight into the picture that VA-API encodes. The encoder is still VA-API's. Where Vulkan can't do it, OpenGL still does. PyroWave isn't affected. If you chose *Vulkan* under *Force a Specific Encoder* because of this, set it back to *Autodetect*.
- Fixed: the Vulkan encoder stretched a picture whose shape differs from the device's. It now has black bars, as with the others.
- The log says how pictures are converted, and how long they took on the PC with each encoder.
- **SteamOS:** a report has what the system said about the graphics card, such as a reset.

## 1.4.0-beta.14 (30 December 2026)

- **Linux and SteamOS: VA-API encodes H.264, HEVC and AV1** where the graphics driver offers it, instead of Vulkan. On a Radeon, an HEVC encoder that Vulkan made in the middle of a game could stand still for ten seconds, and then Gaming Mode started anew and the TV came back. Vulkan is still used where VA-API isn't available or can't do HDR, and can be chosen under *Configuration*, *Advanced*, *Force a Specific Encoder*. PyroWave isn't affected.
- **VA-API on AMD:** *Strictly enforce frame bitrate limits* is on unless you turn it off, so a single frame can't take much more than its share of the bitrate. That suits Wi-Fi better, and is how the Vulkan encoder worked.
- **Changing the codec:** a new encoder has to deliver a picture within a second, or another one is made. Until it does, DuoShine asks it for one four times a second, and doesn't tell DuoLight that the new codec is there.
- **PyroWave takes another bitrate or loss protection without a new encoder,** from the next frame on.
- **SteamOS:** a game only starts once Gamescope has the device's screen with its size and its refresh rate. Before, only the size was looked at, which says nothing when the TV has the same. If Gamescope doesn't take the TV back at the end, it is asked again.

## 1.4.0-beta.13 (30 December 2026)

- **Back to the streaming of 1.4.0-beta.7.** The changes to live bitrate, packet spacing and codec changes from 1.4.0-beta.8 to beta.11 are taken out. *Dynamic Bitrate* in DuoLight 1.3.0-beta.10 to beta.13 no longer finds its counterpart here. What follows is new since beta.7.
- **Changing the codec:** with HDR on SteamOS, the new encoder could start on a capture that was just being replaced. It now waits for the new one. An encoder that fails is tried again, and the codec you chose is kept. Before, the stream went back to the last one.
- **SteamOS: the TV stays dark while a device only starts over,** for up to 20 seconds, instead of showing the game in between. It comes back as before when you leave or the game ends. Needs DuoLight 1.3.0-beta.15.
- Fixed: **SteamOS:** the screen made for a 4K display at 120 Hz was announced to games with about 76 Hz.

## 1.4.0-beta.11 (29 December 2026)

- **Dynamic Bitrate** can check for spare Wi-Fi capacity with DuoLight 1.3.0-beta.13. DuoShine sends the packets of three existing frames a little closer together. These checks keep the current video quality and add no video packets.

## 1.4.0-beta.10 (29 December 2026)

- When changing codecs, DuoShine requests a fresh starting frame and retries the chosen encoder if it stalls. It reports the new codec once that frame is ready to send. An unsupported choice leaves the running stream alone.
- When a change needs a new capture source, as can happen with HDR on SteamOS, DuoShine waits for the old source to finish before using the new one.

## 1.4.0-beta.9 (29 December 2026)

- DuoShine now tells DuoLight how quickly it sends the packets of each frame. This helps Dynamic Bitrate distinguish the PC's own pacing from a slower Wi-Fi connection.

## 1.4.0-beta.8 (29 December 2026)

- **Dynamic bitrate (alpha).** On Wi-Fi, DuoLight can ask for a lower bitrate when packets are lost and raise it again as the connection improves. PyroWave now takes a new limit between frames and keeps the same encoder, even through several quick changes.

## 1.4.0-beta.7 (29 December 2026)

- Fixed: with 10 bits or HDR, PyroWave could begin with a picture of harsh edges on grey, or stay black, right after a game was started or the device's screen changed.

## 1.4.0-beta.6 (29 December 2026)

- **A test of the network.** A paired device can have DuoShine send it test data at one bitrate after another, spaced as a stream is, and see what arrives, what is lost and when. Where the PC can tell, it says how fast its network card is. It needs a DuoLight that has the test.
- **Test clips.** A paired device can ask for a few frames made with the codec, size, frame rate and bitrate of its choice, to see how fast it decodes them. The PC's own encoder makes them from a made-up picture, without a game and without touching its screen.
- **Above 1,200 Mbps,** up to 2,400, for a 2.5 gigabit cable. A very large frame now keeps as much loss protection as still fits, instead of none at all, and a PyroWave frame is never larger than one frame's packets can carry.

## 1.4.0-beta.5 (28 December 2026)

- **Fewer new encoders during a game.** A change of the loss protection or a small change of the bitrate now keeps the running one, and quick steps of the bitrate make one new encoder at the end, not one each. With some graphics drivers, making one during a game is where things can go wrong.
- **Gentler on Wi-Fi.** DuoShine sends each frame more slowly to a device that says it is on Wi-Fi, so that the end of a frame isn't lost in a full queue on the way. It needs a DuoLight that says so.
- Fixed: DuoShine could end by itself when a game was started just as Gaming Mode came up after DuoShine had.
- Fixed: the Vulkan encoder could end DuoShine when it was stopped before it had taken its first picture.
- **SteamOS:** what announces the PC on the network can no longer keep the processor busy, whatever arrives there or fails.
- **SteamOS:** a report names DuoShine's own scripts among the busiest programs, where it only said *python3*.

## 1.4.0-beta.4 (28 December 2026)

- **A game goes on when the device changes its network,** as from Wi-Fi to a cable and back. Picture, sound and controller follow it without a stop, and codec and bitrate change with it. Needs DuoLight 1.3.0-beta.6.
- Fixed: at the start of a game, the picture could go to the place meant for the sound, if the device asked for both at the same moment. Then no picture came.

## 1.4.0-beta.3 (27 December 2026)

- Every PyroWave frame is checked before it is sent. A damaged one is left out and noted in the log. Until now, such a frame could stop DuoLight's picture for good. DuoLight 1.3.0-beta.3 also refuses it by itself.
- **SteamOS:** a report also says what keeps the PC busy: the busiest programs, by name, and the graphics card.

## 1.4.0-beta.2 (27 December 2026)

- Fixed: **SteamOS:** on the device's screen, games were 16:9 with bars at the sides, usually 1920 × 1080. Steam only knows the usual 16:9 sizes for a screen like this one, and sets one of them when a game starts. Now the size Steam calls *Native* is the device's own, and a smaller one keeps the device's shape.
- Fixed: **SteamOS:** after turning on *Let DuoLight change the screen* shortly after a start, nothing seemed to happen for up to a minute. The panel now counts the seconds until Gaming Mode restarts and says why, and *Cancel* leaves everything as it was.
- Fixed: **SteamOS:** *Update* and *Skip This Version*, in the panel and in the notification in Desktop Mode, did nothing for a prerelease.
- **SteamOS:** version 0.5.2 of the panel for Decky, the last one to be installed by hand. From now on, when DuoShine was updated and has a new panel, Decky asks whether to update it. *Update this panel…* asks again.

## 1.4.0-beta.1 (27 December 2026)

- **SteamOS:** DuoLight changes the screen. While you play on your device, Gaming Mode has a screen made for it, with its size, speed and HDR. When you leave, the TV has the picture again, and the game goes on all the while. Until now, Gaming Mode restarted for this, and the TV stayed dark until you switched back. To allow it, turn on *Let DuoLight change the screen* in the panel once, or run `duoshine screen on`. Needs DuoLight 1.3.0.
- **SteamOS:** HDR fits your device's screen. Games are told how bright it really gets, and so is the device. Until now, it was a fixed figure of 4,000 nits.
- **SteamOS:** on the device's screen, Steam's display settings show the switch for HDR.
- PyroWave no longer waits behind the game on the graphics card, which cost frames in demanding games.
- **SteamOS:** if DuoShine is stopped in the middle of a game, the TV and games have their own screen back at once.
- Prereleases have numbers such as 1.4.0-beta.1 and are found with *Include prereleases* on. Versions before this one don't know such numbers, so the first prerelease has to be installed with the command on its release page.
- Version 0.5.0 of the panel for Decky.

## 1.3.1 (27 December 2026)

- **SteamOS:** DuoLight can wake the PC from sleep, over a network cable. SteamOS takes the network card down before it sleeps, unless the connection is set to wait for the signal. DuoShine now sets it. The PC's BIOS has to allow it too, usually as *Wake on LAN*. To turn it off: `duoshine wake off`, or *Wake from DuoLight* in the panel. Needs DuoLight 1.2.2.

## 1.3.0 (27 December 2026)

- **SteamOS:** the wide pictures that Steam shows behind a game are handed over to DuoLight, for its home screen.
- **SteamOS:** pictures that you chose for a game in Steam are used in place of Steam's own.
- **SteamOS:** a newly installed game, or a cover that Steam fetched later, is in the list within five minutes. Until now DuoShine had to start again.
- Fixed: **SteamOS:** some games had no cover, as Steam keeps the pictures of newer games under other names.
- A download that GitHub is too busy for is tried again.

## 1.2.3 (27 December 2026)

- Fixed: with PyroWave, DuoShine could crash when Gaming Mode restarted or the picture changed its size during a stream. A frame the graphics card doesn't finish properly is now left out instead.
- Fixed: **SteamOS:** *A screen for your device* went straight back to the TV on PCs with Gamescope scripts of their own, such as those people write for the HDR of their TV.
- Fixed: **SteamOS:** devices still didn't find the PC by themselves. DuoShine left the announcing to Avahi, which runs on SteamOS but isn't allowed to do it there.
- Fixed: **SteamOS:** with a VPN on, the panel and `duoshine address` showed the VPN's address, at which no device can reach the PC.
- **SteamOS:** *Save a report* in the panel, or `duoshine report`, writes what this PC can do and what went wrong into a file on the desktop, without names and addresses.
- **SteamOS:** when *A screen for your device* goes back to the TV by itself, the panel says why.
- Version 0.3.0 of the panel for Decky.

## 1.2.2 (27 December 2026)

- The codec, HDR, 10-bit and 4:4:4 can be changed while a game runs, without leaving the stream. This needs DuoLight 1.1.1 or newer.
- Fixed: a stream that was ended or changed right after it had begun kept the PC from answering for up to 10 seconds.
- Fixed: after a start that was given up halfway, the next ones failed for up to 10 seconds.
- Fixed: DuoShine could crash when a running stream was changed.
- A picture that can't be made any more no longer stands still for ever: a change the PC can't do is taken back, and otherwise the stream is ended after 5 seconds so that the device can start it again.
- Starting again within a minute is about a second quicker.

## 1.2.1 (26 December 2026)

- Fixed: **SteamOS:** devices didn't find the PC by themselves, and its address had to be typed in. SteamOS keeps the service that Sunshine needs for this turned off, so DuoShine now announces the PC itself.

## 1.2.0 (26 December 2026)

- Security: releases are signed by their maker, with a key that isn't on GitHub. From this version on, DuoShine offers and installs only versions that have this signature, so control of the GitHub account isn't enough to change what is installed.
- **SteamOS:** the installer is one of the release's files, and is on the signed list too.

## 1.1.0 (26 December 2026)

- DuoShine looks for a new version once a day and tells you: in Gaming Mode, in Desktop Mode, on Windows and on the settings page. It installs one after you say yes, and never during a stream. The daily look can be turned off.
- *Check for updates*, in the panel, on the settings page and in the menu beside the clock on Windows, looks at once.
- A choice to include prereleases.
- **SteamOS:** if a new version doesn't start, the one before it is put back.
- **Windows:** if the version before can't be uninstalled, an update goes on all the same, instead of waiting for a click that nobody can give.
- Version 0.2.0 of the panel for Decky.
- Removed Sunshine's setting `notify_pre_releases`, which had no effect.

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
