# Release notes: v1.5.1

**Not published yet.** The body is the text below the first `---`; `tools/release_publish.sh`
sends that part to GitHub. This part is the internal record, filled in as each file is built.

| artifact | machine | built from | gates | played by a person |
|---|---|---|---|---|
| macOS zip | | | | |
| Windows zip | | | | |
| Linux tarball, AppImage | | | | |
| Steam Deck tarball | | | | |

---

## What is new since v1.5.0

- PlayStation 4 and PlayStation 5 controllers now vibrate over Bluetooth, not only over USB. I have tested this with a PlayStation 5 controller on Windows, but not with a PlayStation 4 one, nor on a Mac, Linux or a Steam Deck yet.
- The game's page in RecompLauncher now lists what your computer needs to run it.

After you close the game, the controller stays in the mode that allows vibration until it is switched off. If an older game then reads its buttons wrong, switch the controller off and on again.

See the [changelog](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.5.1/CHANGELOG.md) for the full list.

## Downloads

| system | download |
|---|---|
| Windows 10 or later | `CaseZeroRecompForward-windows-x86_64.zip` |
| Mac, M1 or newer, macOS 15 or later | `CaseZeroRecompForward-macos-arm64.zip` |
| Linux, 64-bit (Ubuntu 22.04 or newer, or equivalent) | `CaseZeroRecompForward-linux-x86_64.AppImage` or `.tar.zst` |
| Steam Deck | `CaseZeroRecompForward-steamdeck-x86_64.tar.gz` |

**You need your own copy of the game**, as its Xbox 360 package. Unpack the download, open it and choose **Install the Game**. Macs need one extra step first: see [how to install](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.5.1/README.md#how-to-install).

**On Steam Deck** there is no launcher: follow the README inside the download to add your game package.

## Coming from an older version

Saves and settings carry over. To skip reinstalling the game, move the `assets` folder from your old game folder into the new one, replacing the one there.

**With RecompLauncher**, the game keeps its saves in that launcher's folder. To bring yours, see [saves and settings](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.5.1/README.md#saves-and-settings).

**If you use a mod that adds zombie types**, set `CZ_ZOMBIE_HEAP_GROWTH_MB=16`, or the game will crash. On Windows, Linux and the Steam Deck, add it as a line in `cz_defaults.env`, next to the game's executable.

## If something goes wrong

Open an issue and attach `cz_runtime.log`, found beside the `assets` folder.
