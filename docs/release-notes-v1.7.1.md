# Release notes: v1.7.1

**A draft on GitHub**, first with the Windows zip only. The body is the text below the first `---`;
`tools/release_publish.sh` sends that part to GitHub. This part is the internal record, filled in as
each file is built.

| artifact | machine | built from | gates |
|---|---|---|---|
| Windows zip | a Windows 11 PC, natively | v1.7.1 | passed; installed the game and reached the title without a window or sound |
| macOS zip | M4 Pro Mac | v1.7.1 | passed; installed the game and reached the title without a window or sound |
| Linux tarball, AppImage | the same Mac, in Docker | v1.7.1 | passed; installed the game and booted in a clean Ubuntu 22.04 container, without graphics or sound. The AppImage was checked as a copy with its three marker bytes zeroed |
| Steam Deck tarball | the same Mac, in Docker | v1.7.1 | passed; installed the game and booted in a clean Ubuntu 22.04 container, without graphics or sound |

---

If something goes wrong, go back to
[v1.7.0](https://github.com/pmarcus93/CaseZeroRecompForward/releases/tag/v1.7.0) and send me
`cz_runtime.log`.

## What is new since v1.7.0

- F6 can now show only the frame rate. Press it again to add the frame graph, again for the full
  performance panel, and once more to turn it off. The same choice is in the settings menu.
- Short stalls, for example on a PC that is low on memory, no longer cut the sound. Sounds play a
  tenth of a second later than before.
- Fixed: in long sessions, the sound could slowly fall behind until small pieces of it were skipped.
- Fixed: a fault in one sound could silence others for the rest of the session.
- The log now says when sound dropped out, and is much shorter.

See the [changelog](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.1/CHANGELOG.md)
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
[how to install](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.1/docs/install.md).

**On Steam Deck** there is no launcher: follow the README inside the download to add your
game package.

## Coming from an older version

Saves and settings carry over. To skip reinstalling the game, move the `assets` folder from
your old game folder into the new one, replacing the one there.

**With RecompLauncher**, the game keeps its saves in that launcher's folder. To bring yours,
see [saves and settings](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.7.1/docs/install.md#saves-and-settings).

**If you use a mod that adds zombie types**, set `CZ_ZOMBIE_HEAP_GROWTH_MB=16`, or the game
will crash. On Windows, Linux and the Steam Deck, add it as a line in `cz_defaults.env`, next
to the game's executable.

## If something goes wrong

Open an issue and attach `cz_runtime.log`, found beside the `assets` folder.
