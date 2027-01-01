# User guide

Installation and the first steps are in the [README](../README.md#installation).

- [SteamOS](#steamos): commands, panel, HDR, DualSense, Desktop Mode
- [Windows](#windows): a screen in the shape of your device
- [Switching from Sunshine](#switching-from-sunshine), and back
- [Updating](#updating) and [uninstalling](#uninstalling)
- [Troubleshooting](#troubleshooting)

## SteamOS

DuoShine is installed in `~/.local/share/duoshine`, its settings are in `~/.config/duoshine`, and it runs as a service of your user account.

### Commands

If the terminal doesn't know `duoshine`, use `~/.local/bin/duoshine`.

| Command | |
| --- | --- |
| `duoshine status` | shows whether DuoShine is running and what is streaming |
| `duoshine pair 1234` | pairs the device that shows these digits |
| `duoshine start`, `duoshine stop` | turns DuoShine on or off, also for later starts of the PC |
| `duoshine games on`, `off` | shows your Steam games one by one, or only Gaming Mode |
| `duoshine address` | shows the PC's address, if the device doesn't find it |
| `duoshine web` | shows the name and password for all settings at https://localhost:47990. The password changes at every start |
| `duoshine open` | opens the settings page in Desktop Mode, with the name and password beside it. **DuoShine** in the app menu does the same |
| `duoshine screen on`, `off` | sets whether DuoLight can [change the screen](#hdr-and-a-screen-for-your-device) while you play |
| `duoshine screen back` | gives the TV the picture back now |
| `duoshine pictures` | shows the [test pictures](#test-pictures). This is what Steam starts when you open them in the panel |
| `duoshine wake on`, `off` | sets whether your device can [wake the PC](#waking-the-pc). Without a word, it shows whether it can |
| `duoshine extras` | shows the [optional extra](#dualsense) |
| `duoshine check` | shows what the PC supports. Changes nothing |
| `duoshine log` | shows the latest messages |
| `duoshine report` | saves all of this, and what keeps the PC busy, as **DuoShine report.txt** on the desktop. *Save a report* in the panel does the same |
| `duoshine update` | looks for a new version, and asks before installing it. [More about updates](#updating) |
| `duoshine uninstall` | removes DuoShine |

`duoshine check`, `duoshine log` and `duoshine report` remove names and addresses, so that the output can be shared.

### The panel in Gaming Mode

With [Decky Loader](https://decky.xyz) installed:

1. Turn on *Developer Mode* in Decky's settings.
2. Choose *Developer, Install Plugin from ZIP File*.
3. Choose `~/.local/share/duoshine/share/DuoShine-decky.zip`.

<p>
  <img src="images/duoshine-panel-playing.png" width="320" alt="The panel while playing: size, frame rate, codec and switches">
  <img src="images/duoshine-panel-pairing.png" width="320" alt="The panel while pairing: the device that asks, and a keypad for its PIN">
</p>

*Preview of the panel. Its look inside Steam may differ slightly.*

The panel uses the commands above. If Decky stops working after a SteamOS update, streaming still works.

### HDR and a screen for your device

SteamOS passes on what the TV shows, without HDR and in the TV's shape. DuoLight can do better if you let it change the screen:

- **While you play on your device,** Gaming Mode has a screen made for it: its exact size and speed, HDR, and the brightness it can show. The TV is dark.
- **When you leave,** the TV has the picture again, at once. If the connection was only lost, it waits a minute for your device to come back.
- **The game goes on** all the while.

This is in version 1.4.0, which is a prerelease at the moment. To allow it, turn on *Let DuoLight change the screen* in the panel, or run `duoshine screen on` in Konsole. Gaming Mode restarts once for that, which closes a running game. In DuoLight, *Settings* then has the choice between a screen made for the device and the TV's. This needs DuoLight 1.3.0. Other clients see what is on the TV.

Good to know:

- **DuoShine's own Gamescope draws Gaming Mode from then on,** on the TV too. Gamescope is the program behind Gaming Mode, and SteamOS's own can't change its screen. SteamOS's stays where it is. It may do because of its rights on the PC what DuoShine's may not: go ahead of a game that keeps the graphics card very busy.
- **If it fails,** SteamOS's own returns by itself, and the panel and `duoshine screen` show why. If the TV should stay dark the first time, switch the PC off by holding its power button. That brings SteamOS's own back too.
- **To undo it,** use the switch in the panel or `duoshine screen off`. Nothing restarts. SteamOS's own Gamescope returns with the next start of Gaming Mode.
- **The TV back right now,** without leaving on the device: `duoshine screen back`.
- **Steam's own resolution setting** lists only the usual 16:9 sizes, up to the largest that fits, and calls that one *Native*. It stands for your device's full size. A smaller one makes a demanding game faster and still fills your device's screen. Steam's own menus always have the full size. A game that remembers a size of its own needs the new one chosen in its settings once.
- Shortly after a start, turning it on waits until Steam has run for a minute, because SteamOS resets Steam after several very short sessions. The panel counts the seconds, and until then you can cancel.

### Test pictures

*Open test pictures* in the panel shows twelve pictures that tell where brightness, black, sharpness, colour or smoothness is lost. They need Gaming Mode, and HDR turned on there for the bright ones.

| Picture | What it shows |
| --- | --- |
| **Black** | nothing after a few seconds. In a dark room, an OLED screen should then look switched off. A grey glow means that one side sends limited RGB and the other expects full |
| **Dark steps** | squares from 0.01 to 2 nits, to see whether dark parts are lost |
| **Brightest** | a square in a frame of 10,000 nits. Raise it until it can't be told from the frame: that is where the screen ends |
| **Bright steps** | squares from 100 to 10,000 nits side by side |
| **Smooth shades** | shades with 10 bits, and one strip with 8 to compare |
| **Edges and size** | a line of one pixel all around, to see whether an edge is cut off; a circle; and lines and rings that show waves as soon as the picture is made larger or smaller on the way |
| **Fine lines** | lines of a single pixel, and red letters on blue. They are only clean at the screen's own size, the lower ones only with 4:4:4 |
| **Full colour** | words that say it: FULL stands out with 4:4:4, HALVED with 4:2:0. With HALVED only in the upper row, it is 4:2:2. Look from your usual seat, and by HDMI first, as some TVs halve the colour themselves |
| **Moving detail** | leaves, letters and fine lines, once still and once moving. If the moving one turns soft or blocky, the codec has too little bitrate |
| **Smooth motion** | the same thing with every picture, every second and every fourth one, such as 120, 60 and 30 a second |
| **Missed pictures** | a grey bar in which a word flashes each time a picture was shown twice or not at all, and fields that light up one after the other, for a slow-motion film. The bar needs a screen with at least 90 pictures a second |
| **Delay** | a square that lights up when you press ▲ or ▼. Film the controller and the screen together in slow motion, and count |

◀ and ▶ change the picture, L1 and R1 go to the next group: light, sharpness, motion. ▲ and ▼ change the brightness or the speed, A hides the words and B leaves. By touch, tap the edges. The lowest lines name the size, whether there is HDR, how bright games are told that the screen gets, and how many pictures a second it takes.

They go the way of a game. So look at the same picture on your device, and by HDMI on the TV: a difference comes from the way in between. The first time, Steam adds *DuoShine Test Pictures* to your library, under *Non-Steam*. You can remove it there. The panel makes it again when you need it.

**Where does it stutter?** The moving ones say how many pictures a second this PC put on its screen, how many were late, and the longest wait, as Gamescope measured them. If that is even and your device isn't, the cause lies after it: the encoder, the network or the device. In *Delay* it is the time from the press arriving on the PC to the light on the PC's screen; what your film shows beyond that is the way there and back. `duoshine report` has these figures as well.

*Open testufo.com* opens [Blur Busters' motion tests](https://testufo.com/) in Steam's own browser. That is a website and nothing of DuoShine's. The browser has no HDR, and can miss pictures by itself, so trust *Smooth motion* and *Missed pictures* more.

### Waking the PC

DuoLight can wake the PC from sleep with **Wake it**. This needs:

- **a network cable** between the PC and your router. SteamOS's Wi-Fi can't be woken by DuoShine;
- **the BIOS:** turn on *Wake on LAN*, sometimes called *Power on by PCI-E*, and turn off *ErP* or *Deep Sleep* if the PC has them;
- **SteamOS:** before it sleeps, it takes the network card down unless the wired connection is set to wait for the signal. DuoShine sets this by itself, without interrupting the network. `duoshine wake` shows whether it worked.

If SteamOS wants a password for the setting, run `duoshine wake on` in Konsole. If the connection already has a setting of its own, DuoShine leaves it alone. `duoshine wake off`, or *Wake from DuoLight* in the panel, puts back what was there, and so does uninstalling.

A PC that was shut down is another matter: whether it can be started this way depends on its BIOS and on SteamOS.

### DualSense

By default, games see a standard controller with rumble. To pass on the touchpad, motion, lights and adaptive triggers of a DualSense, run:

```bash
duoshine extras dualsense
```

It adds one system rule, which needs your password, and explains it first. `duoshine extras dualsense off` removes it. A SteamOS update may remove it too. In that case, run the command again.

### Desktop Mode

DuoShine captures Gaming Mode. To stream the desktop too, open the settings (**DuoShine** in the app menu) and choose another capture method under *Configuration, Audio/Video*. The one for Gaming Mode is `gamescope`.

## Windows

The settings are at https://localhost:47990. At the first start, choose a name and a password there, unless they were kept from Sunshine.

### A screen in the shape of your device

Windows needs a virtual display driver for this. [`duoshine-screen.ps1`](../windows/duoshine-screen.ps1), also part of each [release](https://github.com/DerekDefense/DuoShine/releases/latest), sets up the free, signed [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver) with the sizes of iPhone Duo and iPad Pro, and HDR. It asks before installing the driver. In PowerShell as administrator:

```powershell
powershell -ExecutionPolicy Bypass -File .\duoshine-screen.ps1
```

`-Undo` restores the previous settings.

## Testing the network and the device

A DuoLight that has these tests can ask DuoShine for two things, while no game is being streamed:

- **A test of the network:** DuoShine sends test data to the device at one bitrate after another, up to 2,400 Mbps, spaced as a stream is. The device counts what arrives. Above what the cable or Wi-Fi carries, data is lost, which is what the test is there to show. Anything else on the same network may slow down for the seconds it lasts.
- **Test clips:** DuoShine encodes a few frames of a made-up picture with the codec, size, frame rate and bitrate the device asks for, and the device times how long it takes to decode them.

Both are for paired devices only, and end as soon as a game is started.

## Switching from Sunshine

Only one of the two can run at a time.

### On SteamOS

Turn Sunshine off. It can stay installed, and keeps its settings and paired devices:

| Installed as | Turn off | Turn on again, after `duoshine stop` |
| --- | --- | --- |
| Flatpak (Discover) | quit it from its tray icon, and remove it from *System Settings, Autostart* | start it from the menu |
| service | `systemctl --user disable --now sunshine` (newer versions: `app-dev.lizardbyte.app.Sunshine`) | the same with `enable` |
| Decky plugin | its switch in Quick Access | the same switch |

DuoShine has its own settings and identity. Your devices show it as another PC, which has to be paired once.

### On Windows

DuoShine replaces Sunshine. It uses the same folder and service.

1. Uninstall Sunshine in *Settings, Apps*. If you are asked whether to delete its folder, choose **No** to keep your settings, password and paired devices. This step is important if Sunshine was installed from an `.msi` file: otherwise its program stays in place.
2. Install DuoShine.

To return, uninstall DuoShine, choose **No** again, and install Sunshine. To remove everything, delete `C:\Program Files\Sunshine` after uninstalling.

## Updating

From version 1.1.0, DuoShine looks for a new version once a day and tells you. It installs one only after you say yes, and neither tells you nor installs anything while a device is streaming. Your settings and paired devices stay.

| Where | What you see |
| --- | --- |
| **Gaming Mode** | a message, and *Update to …* at the top of the panel, in place of *Check for updates* |
| **Desktop Mode** | a notification with *Update* and *Skip This Version* |
| **Windows** | a notification beside the clock. Click it to update |
| **Settings page** | the new version and what changed, on the first page |

<img src="images/duoshine-panel-update.png" width="320" alt="The top of the panel in Gaming Mode: a button that updates to the new version, and one that skips it">

- **Look now:** *Check for updates* is at the top of the panel, on the settings page and, on Windows, in the menu beside the clock. In a terminal: `duoshine update`.
- **Prereleases** are early versions for trying out, with numbers such as 1.4.0-beta.1. Turn on *Include prereleases* in the panel or on the settings page, or use `duoshine update prereleases on`.
- **No daily look:** turn off *Look once a day* in the panel or on the settings page, or use `duoshine update automatic off`. The button still works.
- **Only signed versions:** from version 1.2.0, DuoShine takes only what [its maker signed](security.md#who-signs). If it says that a version isn't signed, don't install that one by hand either. If it stays that way, please open an [issue](https://github.com/DerekDefense/DuoShine/issues).
- **If a new version doesn't start** on SteamOS, the one before it is put back.
- **The panel:** when it has a new version too, Decky asks whether to update it. If you said no, *Update this panel…* asks again. Panels before 0.5.2 can't do this yet: install the new one [from its file](#the-panel-in-gaming-mode) once.
- **Versions before 1.4.0** don't find prereleases with such numbers. Install the first one with the command on [its release page](https://github.com/DerekDefense/DuoShine/releases). In 1.4.0-beta.1, the panel finds the next one but can't install it: use `duoshine update` in Konsole, once.
- **Versions before 1.1.0** don't have this yet. On SteamOS, use `duoshine update`. On Windows, install the new version over the old one.

## Uninstalling

- **SteamOS:** `duoshine uninstall` removes the program, its settings and its pairings. Remove the panel in Decky's own list.
- **Windows:** uninstall DuoShine in *Settings, Apps*. Versions before 1.0.2 are called "Sunshine" there.

## Troubleshooting

- **The device doesn't find the PC:** both must be on the same network, and some routers keep Wi-Fi and cable apart. Enter the PC's address on the device (`duoshine address`).
- **DuoShine isn't running after a start:** in rare cases it ends in the first second. Its service starts it again after five seconds.
- **Gaming Mode restarts when a game starts or the device is folded:** SteamOS's Gamescope has a fault that capturing its picture can trigger. DuoShine avoids it, and it didn't occur in 360 folds in a test, but it can't be ruled out. DuoShine's own Gamescope, which draws Gaming Mode after `duoshine screen on`, doesn't have it. Please [report it](https://github.com/DerekDefense/DuoShine/issues) with the output of `duoshine check`.
- **Windows doesn't find programs by name after uninstalling:** the uninstaller, which comes from Sunshine, can damage the last entry of the *Path* variable if it ends in `\`. Open *Edit the system environment variables, Environment Variables, Path* under *System variables*, and replace a `"` at the end of the last line with `\`.
- **Other settings:** see [Sunshine's documentation](README.md#sunshines-documentation).
