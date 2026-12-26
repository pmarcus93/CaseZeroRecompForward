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

**Case Zero Recomp Forward** v1.4.1 is a small update with fixes for Windows, macOS, Linux and the Steam Deck.

## What is new since v1.4.0

- Shorter hitches when you open the pause menu or the map, and when the main menu and the game world first appear.
- Shorter hitches when the game sets up or removes many objects with sounds.
- Textures from places you have left no longer pile up in graphics memory during long sessions.
- The game no longer keeps a copy of every small texture it has ever shown, which took 1 GB of memory and disk on one PC.
- More memory for loading the world around you.

The memory changes could improve the slowdown some players may see in long sessions on devices like the Steam Deck ([#54](https://github.com/pmarcus93/Dead_Rising_2_Case_Zero_Xenon_Recomp/issues/54)). I haven't confirmed this on a Deck yet.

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

**If you use a mod that adds zombie types**, set `CZ_ZOMBIE_HEAP_GROWTH_MB=16`, or the game will crash. On Windows, Linux and the Steam Deck, add it as a line in `cz_defaults.env`, next to the game's executable. The memory that was set aside for those mods now goes to the world.

## If something goes wrong

Open an issue and attach `cz_runtime.log`, found beside the `assets` folder.
