# Release notes: v1.6.0

**Not published yet.** The body is the text below the first `---`; `tools/release_publish.sh`
sends that part to GitHub. This part is the internal record, filled in as each file is built.

| artifact | machine | built from | gates | played by a person |
|---|---|---|---|---|
| macOS zip | | | | |
| Windows zip | | | | |
| Linux tarball, AppImage | | | | |
| Steam Deck tarball | | | | |

---

## What is new since v1.5.1

- With a frame cap on, the game reacts sooner to the controller, mouse and keyboard. I have measured this on a Mac, but not on Windows, Linux or a Steam Deck yet.
- On Mac, with a frame cap on, the game prepares two frames ahead instead of three. A Mac that cannot hold its cap may run slightly slower.
- New setting: quick camera, off by default. Below 60 fps, the camera follows the stick as quickly as at 60.
- Zombie detail now starts at 1.0, the original game's level, instead of 2.0 (it was already 1.0 on the Steam Deck). If the game has already saved your settings, yours stays as it is. To see detailed zombies from farther away, raise it in the settings.
- On Mac, MetalFX upscaling is now on by default, for a sharper picture when the window is larger than the game's resolution. Settings you have already saved stay as they are.
- On ultrawide screens, cutscenes fill the screen without losing the top and bottom of the picture. I have checked two of them, so please open an issue if another one looks wrong at the sides.
- On ultrawide screens, the view no longer stretches when the camera is pushed close to Chuck, and the face of his watch is no longer squeezed.
- The performance panel (F6) has a new look.
- New setting on Mac: Metal overlay, off by default. It shows Apple's own performance graph while you play.
- New icon, which the Windows program file now has too, along with a name and a version number.

See the [changelog](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.6.0/CHANGELOG.md) for the full list.

## Downloads

| system | download |
|---|---|
| Windows 10 or later | `CaseZeroRecompForward-windows-x86_64.zip` |
| Mac, M1 or newer, macOS 15 or later | `CaseZeroRecompForward-macos-arm64.zip` |
| Linux, 64-bit (Ubuntu 22.04 or newer, or equivalent) | `CaseZeroRecompForward-linux-x86_64.AppImage` or `.tar.zst` |
| Steam Deck | `CaseZeroRecompForward-steamdeck-x86_64.tar.gz` |

**You need your own copy of the game**, as its Xbox 360 package. Unpack the download, open it and choose **Install the Game**. Macs need one extra step first: see [how to install](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.6.0/README.md#how-to-install).

**On Steam Deck** there is no launcher: follow the README inside the download to add your game package.

## Coming from an older version

Saves and settings carry over. To skip reinstalling the game, move the `assets` folder from your old game folder into the new one, replacing the one there.

**With RecompLauncher**, the game keeps its saves in that launcher's folder. To bring yours, see [saves and settings](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.6.0/README.md#saves-and-settings).

**If you use a mod that adds zombie types**, set `CZ_ZOMBIE_HEAP_GROWTH_MB=16`, or the game will crash. On Windows, Linux and the Steam Deck, add it as a line in `cz_defaults.env`, next to the game's executable.

## If something goes wrong

Open an issue and attach `cz_runtime.log`, found beside the `assets` folder.
