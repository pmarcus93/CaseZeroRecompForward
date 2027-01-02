# Release notes: v1.7.2

**Published on 2027-01-02.** The body is the text below the first `---`; `tools/release_publish.sh`
sends that part to GitHub. This part is the internal record, filled in as each file is built.

| artifact | machine | built from | gates |
|---|---|---|---|
| Windows zip | | | |
| macOS zip | M4 Pro Mac | `v1.7.2` | passed; the zip also reached the title menu without a window or sound |
| Linux tarball, AppImage | | | |
| Steam Deck tarball | | | |

---

If something goes wrong, go back to
[v1.7.1](https://github.com/pmarcus93/CaseZeroRecompForward/releases/tag/v1.7.1) and send me
`cz_runtime.log`.

## What is new since v1.7.1

- World Detail now also covers props such as mailboxes, bins and newspaper boxes. Raise it in the
  settings and they appear from up to twice as far. Nothing changes at the default, 1.0, and loading
  takes a little longer with it raised. Things still pop in, even at the highest setting.
- Fixed: on ultrawide screens, the title screen was zoomed in and lost a quarter of its height. On
  16:10 screens it lost its sides.
- Fixed: in cutscenes on ultrawide screens, objects popped in and out near the sides of the picture.

See the [changelog](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.2/CHANGELOG.md)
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
[how to install](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.2/docs/install.md).

**On Steam Deck** there is no launcher: follow the README inside the download to add your
game package.

## Coming from an older version

Saves and settings carry over. To skip reinstalling the game, move the `assets` folder from
your old game folder into the new one, replacing the one there.

**With RecompLauncher**, the game keeps its saves in that launcher's folder. To bring yours,
see [saves and settings](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.2/docs/install.md#saves-and-settings).

**If you use a mod that adds zombie types**, set `CZ_ZOMBIE_HEAP_GROWTH_MB=16`, or the game
will crash. On Windows, Linux and the Steam Deck, add it as a line in `cz_defaults.env`, next
to the game's executable.

## If something goes wrong

Open an issue and attach `cz_runtime.log`, found beside the `assets` folder.
