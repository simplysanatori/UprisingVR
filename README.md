# Uprising VR

Kid Icarus: Uprising in VR, on the Valve Steam Frame, PC VR, Meta Quest and VIVE XR Elite.

It's an app for this one game, built from my [Azahar VR](https://github.com/simplysanatori/AzaharVR), which is based on [Azahar](https://github.com/azahar-emu/azahar) and [CitraVR](https://github.com/amwatson/CitraVR).

![Uprising VR](docs/images/cover.png)

**[Download Uprising VR](https://github.com/simplysanatori/UprisingVR/releases)**

0.1.0 is a pre-release for testing. I've only played it on the Steam Frame. The Windows, Linux, Quest and XR Elite versions still need tests in a headset, and [bug reports](https://github.com/simplysanatori/UprisingVR/issues) are welcome.

## Features

- **Angel's Aim**: first person in 6DoF, with the weapon in your hand
- **Big Screen**: the whole game on one large screen in VR, in 3D
- **Flat**: a normal window, for mouse and keyboard or a gamepad (not on Quest and XR Elite)
- Switch between them at any time
- Battles and menus on one screen, with a HUD you can move
- Cheats, mods and texture packs in the VR menu
- Multiplayer rooms with a code for friends

## Pictures

**Angel's Aim**

<img src="docs/images/screenshots/angels-aim-land.jpg" alt="A land battle in Angel's Aim" width="49%"> <img src="docs/images/screenshots/angels-aim-air.jpg" alt="A flight in Angel's Aim" width="49%">

**Flat**

<img src="docs/images/screenshots/flat-land.jpg" alt="A land battle in Flat" width="49%"> <img src="docs/images/screenshots/flat-air.jpg" alt="A flight in Flat" width="49%">

**The game's menus**

<img src="docs/images/screenshots/game-hub.jpg" alt="The main menu of the game" width="49%"> <img src="docs/images/screenshots/game-weapons.jpg" alt="The weapons page" width="49%">

**VR menu**

<img src="docs/images/screenshots/menu-main.jpg" alt="The Main tab" width="49%"> <img src="docs/images/screenshots/menu-settings.jpg" alt="The Settings tab" width="49%">

## How it works

The game runs on the headset itself, or on your PC for PC VR. You supply your own copy of the game. Nothing of the game is in the app.

## Requirements

- A Steam Frame, Meta Quest 2, 3, 3S or Pro, VIVE XR Elite, or a PC with an OpenXR headset
- On a PC: Windows (64-bit) or Linux (x86-64, Ubuntu 24.04 or newer, or another distribution as new), and a graphics card with Vulkan
- Your own Kid Icarus: Uprising, decrypted, as a `.3ds`, `.cci` or `.cxi` file: the European game, or the American one (Rev 1)

## Install

<details><summary>Steam Frame</summary>

1. Download `uprising-vr-<version>-linux-arm64.tar.gz` from [Releases](https://github.com/simplysanatori/UprisingVR/releases).
2. Unpack and install it:

   ```sh
   cd ~/Downloads
   tar -xzf uprising-vr-<version>-linux-arm64.tar.gz
   uprising-vr-<version>-linux-arm64/install.sh
   ```

3. Start **Uprising VR** from your Steam library.

Or add `simplysanatori/UprisingVR` in [Frametanium Plus](https://github.com/simplysanatori/FrametaniumPlus).

</details>
<details><summary>Windows</summary>

1. Download `uprising-vr-<version>-windows-x86_64.zip` and unzip it anywhere.
2. Start SteamVR, then `uprising-vr.exe`.

</details>
<details><summary>Linux</summary>

1. Download `uprising-vr-<version>-linux-x86_64.tar.gz` and unpack it.
2. Start SteamVR, then `uprising-vr.sh`. For a window, run `uprising-vr.sh --flat`.

</details>
<details><summary>Meta Quest and VIVE XR Elite</summary>

1. Turn on developer mode (Quest) or USB debugging (XR Elite).
2. Download `uprising-vr-<version>-quest.apk` or `uprising-vr-<version>-xr-elite.apk`.
3. Install it with [SideQuest](https://sidequestvr.com/setup-howto), or with `adb install -r` and the file's name.
4. Start **Uprising VR** and allow access to files when it asks.

</details>

## First run

1. Put your game in `Games/UprisingVR` in your home folder (Quest and XR Elite: `UprisingVR/roms` on the headset).
2. If you have Azahar VR, choose **Copy** to bring your save, settings and texture packs, or **Start Fresh**.
3. On a standalone headset, choose **Prepare** when it asks to prepare shaders. It makes the game smoother.

## Controls

These are the defaults on the Steam Frame in Angel's Aim. **Controls** in the VR menu shows yours.

| Button | What it does |
|---|---|
| Right trigger | Fire |
| Left trigger | Use a power. In the air: special attack |
| Bumpers | Previous or next power |
| Left stick | Move. Flick it to dash |
| Right stick | Turn |
| Right grip | Free the aim |
| **Menu** | Pause |
| Hold **Menu** for 1 second | VR menu |
| **View**, then right bumper | Quick Save |
| **View**, then left bumper held | Quick Load |

All of them, and the mouse and keyboard: [user guide](docs/USER_GUIDE.md#controls).

## Update and uninstall

Install the new version over the old one. To remove it from the Steam Frame:

```sh
~/Games/UprisingVR/app/uninstall.sh
```

`--purge` removes your saves and settings too. Your game file stays.

## Troubleshooting

- **This Copy Is Encrypted**: the file has to be a decrypted copy.
- **The First American Version Can't Be Played**: you need Rev 1.
- No picture in the headset on a PC: start SteamVR first.
- The Steam Frame installer can't reach Steam: open Steam and run `install.sh` again.

## Reporting a problem

Choose **Report a Problem** in the VR menu's **Settings**. It saves a zip. Check it, then attach it to an [issue](https://github.com/simplysanatori/UprisingVR/issues).

## More

- [User guide](docs/USER_GUIDE.md)
- [AGENTS.md](AGENTS.md): for developers and AI agents
- [Changelog](CHANGELOG.md)

## Support

https://ko-fi.com/sana748653

## Credits

- [Azahar](https://github.com/azahar-emu/azahar) and [Citra](https://github.com/citra-emu/citra): the emulator
- [CitraVR](https://github.com/amwatson/CitraVR) by amwatson: the start of the VR version
- [UprisingHack](https://github.com/patricksmill/UprisingHack) by fearkov and Patrick Mill: 60 FPS, the one-screen layout, dodging on a button, and mouse, stick and gyro aiming started from their work
- [Sharkive](https://github.com/FlagBrew/Sharkive) by FlagBrew: cheats

The emulator is the work of hundreds of people. Their full history is in the [Azahar](https://github.com/azahar-emu/azahar) repository.

Everything else is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Licence

GPL-3.0-or-later ([LICENSE.txt](LICENSE.txt)). Kid Icarus: Uprising is a game by Project Sora and Nintendo. Uprising VR is an unofficial fan project, not affiliated with or endorsed by them.

## How this was made

I started this project and used AI (Claude) to speed up development. I write, review and fix code by hand all the way through, keep the AI's work checked and reined in, and aim to keep the port as lightweight as possible. I test it on my own Steam Frame.
