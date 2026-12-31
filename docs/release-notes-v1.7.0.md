# Release notes: v1.7.0

**Published on 2026-12-31**, first as a pre-release and later that day as the full release, with
the same files. The body is the text below the first `---`; `tools/release_publish.sh` sends that
part to GitHub. This part is the internal record, filled in as each file is built.

| artifact | machine | built from | gates | played by a person |
|---|---|---|---|---|
| macOS zip | M4 Pro Mac | v1.7.0 | not recorded | not recorded |
| Windows zip | a Windows 11 PC, natively | v1.7.0 | passed; installed the game and reached the title without a window or sound | not recorded |
| Linux tarball, AppImage | the same Mac, in Docker | v1.7.0 | not recorded | not recorded |
| Steam Deck tarball | the same Mac, in Docker | v1.7.0 | not recorded | not recorded |

The Windows zip was configured with `-fmacro-prefix-map`, which is not in the tag, so that its exe does
not hold the path of its build folder. No source differs from the tag.

---

If something goes wrong, go back to
[v1.6.1](https://github.com/pmarcus93/CaseZeroRecompForward/releases/tag/v1.6.1) and send me
`cz_runtime.log`.

## What is new since v1.6.1

- A frame cap now keeps exact step with the screen. Before, the delay grew slowly and then dropped
  back, about every two minutes at 72 fps on a 144 Hz screen.
- Started from RecompLauncher, the game now reports its 12 achievements to it as you earn them.
  Achievements there are still in testing, and I have only tried this on a Mac.
- Fixed: the game drew the inside of objects as well as their outside, which could make some of them
  flicker.
- On 16:10 screens such as the Steam Deck's, cutscenes now show the whole width of every shot, and
  more above and below it.
- Fixed on Mac: X (Square) on a controller could do nothing after a click on PLAY in the launcher, or
  after a click back into the game from another app, until the next click.
- On Mac, MetalFX upscaling is off by default again, because it could make crowds uneven. If your
  settings were already saved, yours stays as it is: turn it off if crowds stutter.
- On Mac, the app now has its own icon, the desert road at sunset that the Windows version uses.

See the [changelog](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.0/CHANGELOG.md)
for the details.

## Downloads

| system | download |
|---|---|
| Windows 10 or later | `CaseZeroRecompForward-windows-x86_64.zip` |
| Mac, M1 or newer, macOS 15 or later | `CaseZeroRecompForward-macos-arm64.zip` |
| Linux, 64-bit (Ubuntu 22.04 or newer, or equivalent) | `CaseZeroRecompForward-linux-x86_64.AppImage` or `.tar.zst` |
| Steam Deck | `CaseZeroRecompForward-steamdeck-x86_64.tar.gz` |

**You need your own copy of the game**, as its Xbox 360 package. Unpack the download, open it
and choose **Install the Game**. Macs need one extra step first: see
[how to install](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.0/docs/install.md).

**On Steam Deck** there is no launcher: follow the README inside the download to add your
game package.

## Coming from an older version

Saves and settings carry over. To skip reinstalling the game, move the `assets` folder from
your old game folder into the new one, replacing the one there.

**With RecompLauncher**, the game keeps its saves in that launcher's folder. To bring yours,
see [saves and settings](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.0/docs/install.md#saves-and-settings).

**If you use a mod that adds zombie types**, set `CZ_ZOMBIE_HEAP_GROWTH_MB=16`, or the game
will crash. On Windows, Linux and the Steam Deck, add it as a line in `cz_defaults.env`, next
to the game's executable.

## If something goes wrong

Open an issue and attach `cz_runtime.log`, found beside the `assets` folder.
