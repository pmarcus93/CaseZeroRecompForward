# Installing Case Zero Recomp Forward

You need:

- your copy of the game as its Xbox 360 package, one file of about 825 MB with no extension;
- a GPU and driver with **Vulkan 1.3** (the Mac app brings its own);
- about 2 GB of free space.

## 1. Download and unpack

Get the file for your system from the
[Releases](https://github.com/pmarcus93/CaseZeroRecompForward/releases) page and unpack it anywhere.

| system | file |
|---|---|
| Windows 10 or later, x86-64 | `CaseZeroRecompForward-windows-x86_64.zip` |
| Mac, M1 or newer, macOS 15 or later | `CaseZeroRecompForward-macos-arm64.zip` |
| Linux, x86-64 (Ubuntu 22.04 or newer, or equivalent) | `CaseZeroRecompForward-linux-x86_64.AppImage` or `.tar.zst` |
| Steam Deck | `CaseZeroRecompForward-steamdeck-x86_64.tar.gz` |

If it doesn't work for you, please
[open an issue](https://github.com/pmarcus93/CaseZeroRecompForward/issues) and use the
[original v1.1.3](https://github.com/wivi514/Dead_Rising_2_Case_Zero_Xenon_Recomp/releases).

## 2. Open it

**Windows:** open `cz_runtime.exe`. If Windows says it protected your PC, choose **More info**,
then **Run anyway**: the program is not signed.

**Mac:** Apple has not notarized the app, so macOS blocks it until you do this once:

1. Open **Terminal**, type `xattr -dr com.apple.quarantine` and a space.
2. Drag the unpacked `CaseZeroRecompForward` folder onto the Terminal window and press Enter.
   It prints nothing when it works.
3. Open `CaseZeroRecompForward.app`. Always keep it in the same folder as `assets`.

**Linux:** allow the AppImage to run (`chmod +x` on the file), then open it. From the `.tar.zst`,
open `cz_runtime`.

**Steam Deck:** there is no launcher. Follow the README inside the download instead of step 3.

## 3. Install the game and play

1. In the launcher, choose **INSTALL THE GAME** and pick your game package, or drag it onto
   the window.
2. When it says **GAME INSTALLED**, choose **PLAY**.

The first start takes a little longer, while the game is unpacked and prepared.

## Saves and settings

They live outside the game folder, so you can delete or replace it freely:

- Windows: `Saved Games\Dead Rising 2 Case Zero\`
- Mac: `~/Library/Application Support/Dead Rising 2 Case Zero/`
- Linux: `~/.local/share/Dead Rising 2 Case Zero/`

**Using [RecompLauncher](https://recomplauncher.com)?** It keeps everything in the game's own folder
instead, under `recompdata`. To bring your saves, close the game and copy the `default` folder from
the place above into `recompdata/saves/`.

**Coming from v1.1.3?** They carry over by themselves. To skip installing the game again, move
the old folder's `assets` into the new one, replacing the one there.

If something does not work, see [troubleshooting and bug reports](playing.md#if-something-goes-wrong).
