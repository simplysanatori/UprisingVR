# AGENTS.md

For developers and coding agents. The README is for players, the settings and controls are in [docs/USER_GUIDE.md](docs/USER_GUIDE.md).

Uprising VR is a second program in Azahar VR's source tree. It links Azahar VR's libraries, and everything of its own is in `src/uprising_vr/`. Azahar VR's own program still builds from this tree, so a change in shared code has to leave it as it is: names, folders and links come from `Common::FrameApp::Identity` (`src/common/frame_app.h`), and ours are in `src/uprising_vr/identity.h`.

[docs/AZAHAR-VR.md](docs/AZAHAR-VR.md), [docs/TECHNICAL.md](docs/TECHNICAL.md) and [docs/TECHNICAL_NOTES.md](docs/TECHNICAL_NOTES.md) describe the shared part. They're Azahar VR's, and the player documents they link to are in [its repository](https://github.com/simplysanatori/AzaharVR).

## Where things are

| Folder in `src/uprising_vr/` | What |
|---|---|
| `launcher/` | the start: finds and checks the game, the first start's page, one copy at a time |
| `data/` | the copy from Azahar VR |
| `one_screen/ways/` | Angel's Aim, Big Screen and Flat, and the settings each of them keeps |
| `one_screen/shape/`, `hud/`, `menus/`, `prompts/` | the game's two screens as one: the picture's shape, battles, the game's menus, button pictures |
| `one_screen/aim/` | mouse, right stick and gyro |
| `refresh/` | more than 60 FPS in the window |
| `shaders/` | Prepare Shaders and its lists |
| `menu/`, `look/` | the menu's rows and how it's drawn |
| `window/`, `display/` | the window, the second window, the webcam |
| `rooms/` | room codes and the router |
| `cheats/`, `play/` | the app's own cheats, dodge, walk, camera |
| `tests/` | `uprising_vr_tests` |

`src/common/frame_way.h` is the one header the shared code asks which way is on.

## Build

`-DENABLE_UPRISING_VR=ON` with `ENABLE_QT` and `ENABLE_FRAME_XR`, target `uprising_vr`, tests `uprising_vr_tests`. The exact options of each release build are in `.github/workflows/`. The package scripts are in `steam-frame/uprising/`.

## Rules

- No game data, and nothing made from it, in the repository or a release. The weapon models and the shaders are made on the player's device from their own copy. The shader lists hold settings, offsets and checksums.
- UprisingHack's parts are under the MIT License. Say so where new ones come in, and in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
- Run `steam-frame/privacy-check.sh` before a commit.

## History

The repository starts from Azahar VR 1.6.0 and Azahar 2127.1.1. Their history isn't in `main`; it's in their own repositories. The work on Uprising VR before 0.1.0 is one commit.
