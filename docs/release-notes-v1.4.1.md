# Release notes: v1.4.1

**Not published yet.** The body is the text below the first `---`; `tools/release_publish.sh`
sends that part to GitHub. This part is the internal record, filled in as each file is built.

| artifact | machine | built from | gates | played by a person |
|---|---|---|---|---|
| macOS zip | | | | |
| Windows zip | | | | |
| Linux tarball, AppImage | | | | |
| Steam Deck tarball | | | | |

---

## What is new since v1.4.0

- Shorter hitches when you open the pause menu or the map, when the main menu and the game world first appear, and when many objects with sounds are set up or removed.
- Old textures no longer pile up in memory or on disk. This could improve the slowdown in long sessions on devices like the Steam Deck ([#54](https://github.com/pmarcus93/Dead_Rising_2_Case_Zero_Xenon_Recomp/issues/54)), but I haven't confirmed it on a Deck yet.
- More memory for loading the world around you.
- The crowbar no longer shows white, black or another object's colours after you have played for a while.

See the [changelog](https://github.com/pmarcus93/Dead_Rising_2_Case_Zero_Xenon_Recomp/blob/v1.4.1/CHANGELOG.md) for the full list.

## Downloads

| system | download |
|---|---|
| Windows 10 or later | `CaseZeroRecompForward-windows-x86_64.zip` |
| Mac, M1 or newer, macOS 15 or later | `CaseZeroRecompForward-macos-arm64.zip` |
| Linux, 64-bit (Ubuntu 22.04 or newer, or equivalent) | `CaseZeroRecompForward-linux-x86_64.AppImage` or `.tar.zst` |
| Steam Deck | `CaseZeroRecompForward-steamdeck-x86_64.tar.gz` |

**You need your own copy of the game**, as its Xbox 360 package. Unpack the download, open it and choose **Install the Game**. Macs need one extra step first: see [how to install](https://github.com/pmarcus93/Dead_Rising_2_Case_Zero_Xenon_Recomp/blob/v1.4.1/README.md#how-to-install).

**On Steam Deck** there is no launcher: follow the README inside the download to add your game package.

## Coming from an older version

Saves and settings carry over. To skip reinstalling the game, move the `assets` folder from your old game folder into the new one, replacing the one there.

**If you use a mod that adds zombie types**, set `CZ_ZOMBIE_HEAP_GROWTH_MB=16`, or the game will crash. On Windows, Linux and the Steam Deck, add it as a line in `cz_defaults.env`, next to the game's executable.

## If something goes wrong

Open an issue and attach `cz_runtime.log`, found beside the `assets` folder.
