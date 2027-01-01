# Uprising VR user guide

## The game

Uprising VR plays the European game and the American one (Rev 1). The first American version and the Japanese one can't be played. The file has to be decrypted, as a `.3ds`, `.cci` or `.cxi` file. A `.cia` file doesn't work.

Put it in `Games/UprisingVR` in your home folder, or choose the file when the app asks. On a Quest or XR Elite the folder is `UprisingVR/roms` on the headset. A game that's already in Azahar VR's folder is found too.

## Three ways to play

Pick one at the top of **Main** in the VR menu. It changes at once, in the middle of a battle too.

- **Angel's Aim**: you stand where Pit does and aim with your hand. Battle displays, menus and the pause float in front of you. **Bottom Screen** can be on your wrist.
- **Big Screen**: the whole game on one large screen in VR. **3D** turns the depth on or off, and **3D Depth** sets how strong it is.
- **Flat**: a window. Aim with the mouse, the right stick or the gyro. **Frame Rate** can follow your display, and **Aspect Ratio** goes up to 32:9. A Quest or XR Elite has no Flat.

Each way keeps its own settings.

## First start

- **Copy from Azahar VR?** brings your save, settings, texture packs, mods and cheats. Azahar VR's files stay as they are. Close Azahar VR first. On a Quest, texture packs that Azahar VR downloaded can't be copied: download them again under **Mods**.
- **Prepare Shaders?** builds the game's shaders before you play. I recommend it on a standalone headset. You can **Skip** it, and start it later in **Settings**, **Graphics**.

## Controls

**Controls** in the VR menu shows your own buttons. **Edit Controls** there changes them.

### Steam Frame, in Angel's Aim

![Steam Frame controls](images/controls-frame.png)

| Button | What it does |
|---|---|
| Right trigger | Fire |
| Left trigger | Use Power. In the air: Special Attack |
| Left and right bumper, D-pad left and right | Previous Power, Next Power |
| Left stick | Move. Flick it to dash |
| Right stick | Turn |
| R3 | Switch Camera |
| L3 | Show or Hide Bottom Screen |
| Right grip | Free the Aim |
| **A**, **B** | Back, Confirm |
| **Y** | Change View |
| **Menu** | Pause |

With **Motion Controls** on **Left Controller**, the triggers change places.

| Shortcut | What it does |
|---|---|
| Hold **Menu** for 1 second | VR menu |
| Hold **View** for 1.5 seconds | Quit |
| Hold R3 for 1 second | Reset Screens and View |
| **View** + right bumper | Quick Save |
| **View** + left bumper held | Quick Load |
| **View** + right trigger | Fast Forward On or Off |
| Both bumpers + **View** + **Menu** | Switch VR and Flat |

### Quest, XR Elite and other controllers

| Shortcut | What it does |
|---|---|
| Hold **Menu** for 1 second | VR menu |
| **Menu** + right grip | Quick Save |
| **Menu** + left grip held | Quick Load |
| **Menu** + right trigger | Fast Forward On or Off |

On Valve Index controllers the right trackpad is **Menu**.

### Mouse and keyboard, in Flat

| | Keyboard | Mouse |
|---|---|---|
| Move | W A S D | |
| Walk | Left Shift | |
| Aim | | Move the mouse |
| Fire | Space | Left click |
| Use Power | E | Middle click |
| Previous Power, Next Power | Q, R | Wheel |
| Special Attack (air) | Q, E, R | Middle click, wheel |
| Dodge | Left Ctrl | |
| Change View | V | Right click |
| Pause | P, Tab | |
| Confirm, Back | Enter, Backspace | |
| VR menu | Esc | |

## Cheats, mods and texture packs

- **Cheats** has a few of my own at the top, such as **Infinite Health**. **Download** gets the rest, and **Add Cheat** takes a code.
- **999,999 Hearts** stays in your save after you turn it off.
- **Mods** lists what fits your version of the game, and installs a zip you already have.

Mods and packs come from their authors' own pages.

## Multiplayer

**Settings**, **General**, **Multiplayer** makes a room or joins one. In the game, choose Together and then Nearby.

- **Create Room** shows a code. Give it to your friends.
- **Let Friends Join over the Internet** asks your router to open UDP port 24872, and to close it with the room. If the router says no, open the port yourself or let a friend create the room.
- There's no pause, fast forward or save state while you're in a room.

## Saves and settings

| | Folder |
|---|---|
| Steam Frame, Linux | `~/.local/share/UprisingVR` |
| Windows | `%APPDATA%\UprisingVR` |
| Windows, portable | a `user` folder beside `uprising-vr.exe`, if you make one |
| Quest, XR Elite | `UprisingVR` on the headset |

On a Quest or XR Elite, allow file access for Uprising VR in the headset's settings. Without it, saves go in the app's own folder, and they don't move when you allow it later.

**Autosave** is in **Settings**, **General**. Save states from Azahar VR don't load here.

## Steam Frame installer

`install.sh --dry-run` shows each step and changes nothing. `uninstall.sh` takes `--dry-run` too, and `--purge` removes saves, settings and texture packs as well.

## Reporting a problem

**Settings**, **General**, **Report a Problem** has **See What's Sent** and **Save Report**. Nothing is sent from the app. Check the zip, then attach it to an [issue](https://github.com/simplysanatori/UprisingVR/issues).
