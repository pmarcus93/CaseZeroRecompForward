# Release notes: v1.6.1

**Published on 2026-12-30**, first as a pre-release and later that day as the full release, with
the same files. The body is the text below the first `---`; `tools/release_publish.sh`
sends that part to GitHub. This part is the internal record, filled in as each file is built.

Supersedes the retired v1.6.0 tag (`56cb188`), whose draft release was never published. Every
file for 1.6.1 must be built fresh from the v1.6.1 tag; none of v1.6.0's files can be reused.

| artifact | machine | built from | gates | played by a person |
|---|---|---|---|---|
| macOS zip | M4 Pro Mac | v1.6.1 | passed | no |
| Windows zip | the same Mac, cross-built | v1.6.1 | passed, under Wine | no; a close test build on Linux, through Wine 11 |
| Linux tarball, AppImage | the same Mac, in Docker | v1.6.1 | passed | no |
| Steam Deck tarball | the same Mac, in Docker | v1.6.1 | passed | no |

---

The Windows version is built in a new way and I have not played it on Windows yet. I have
played a test build close to this version on Linux, through Wine 11, and it worked fine. If
something goes wrong, use
[v1.5.1](https://github.com/pmarcus93/CaseZeroRecompForward/releases/tag/v1.5.1) and send me
`cz_runtime.log`.

Microsoft's antivirus may flag the Linux version as `Wacatac`. I believe this is a false alarm:
it is an automatic guess, and no other antivirus on VirusTotal flagged the AppImage. You can
compare your download with `SHA256SUMS`.

## What is new since v1.5.1

- With a frame cap on, the game reacts sooner to the controller, mouse and keyboard. I have
  measured this on a Mac (from about 113 to 34 ms at 30 fps, and 57 to 15 ms at 60), but not yet
  on Windows, Linux or a Steam Deck.
- Above about 100 fps, moving a stick takes effect on the frame that reads it, instead of
  waiting for the game's next controller poll.
- On Mac, with a frame cap on, the game prepares two frames ahead instead of three. A Mac that
  cannot hold its cap may run slightly slower.
- New setting: quick camera, off by default. Below 60 fps, the camera follows the stick as
  quickly as at 60.
- Zombie detail now starts at 1.0, the original game's level, instead of 2.0 (it was already
  1.0 on the Steam Deck). If the game has already saved your settings, yours stays as it is. To
  see detailed zombies from farther away, raise it in the settings.
- On Mac, MetalFX upscaling is now on by default, for a sharper picture when the window is
  larger than the game's resolution. Settings you have already saved stay as they are.
- On ultrawide screens, cutscenes fill the screen without losing the top and bottom of the
  picture. I have checked two of them, so please open an issue if another one looks wrong at
  the sides.
- On ultrawide screens, the view no longer stretches for a moment when the camera is pushed
  close to Chuck, for example when turning around in the safe house bathroom.
- On ultrawide screens, the face of Chuck's watch is no longer squeezed.
- The performance panel (F6) has a new look, with clearer text, a larger frame rate and a blue
  frame graph that still turns red on an uneven frame.
- On Mac, the performance panel (F6) now shows when each frame really reached the screen, and
  whether late frames were down to the game, the graphics chip or the screen.
- New setting on Mac: Metal overlay, off by default. It shows Apple's own performance graph
  while you play, without restarting the game. It needs macOS 13 or later.
- New icon, a desert road at sunset, which the Linux AppImage and the Windows program file now
  use. On Windows the program file also has a name and a version number.
- The Windows download now includes `msvcp140_2.dll`, a Visual C++ runtime file that some PCs
  were missing.
- Fixed a crash that could happen a few seconds after starting, as the main menu loads. The
  same fault could also damage saved shader data so the game would not start again. Shader data
  saved by earlier versions is now replaced once, so a game that stopped starting should work again.

See the [changelog](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.6.1/CHANGELOG.md)
for the full list.

## Downloads

| system | download |
|---|---|
| Windows 10 or later | `CaseZeroRecompForward-windows-x86_64.zip` |
| Mac, M1 or newer, macOS 15 or later | `CaseZeroRecompForward-macos-arm64.zip` |
| Linux, 64-bit (Ubuntu 22.04 or newer, or equivalent) | `CaseZeroRecompForward-linux-x86_64.AppImage` or `.tar.zst` |
| Steam Deck | `CaseZeroRecompForward-steamdeck-x86_64.tar.gz` |

**You need your own copy of the game**, as its Xbox 360 package. Unpack the download, open it
and choose **Install the Game**. Macs need one extra step first: see
[how to install](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.6.1/README.md#how-to-install).

**On Steam Deck** there is no launcher: follow the README inside the download to add your
game package.

## Coming from an older version

Saves and settings carry over. To skip reinstalling the game, move the `assets` folder from
your old game folder into the new one, replacing the one there.

**If you have a test build labelled 1.6.0**, replace it with this one. Version 1.6.0 was never
published: it only ever existed as a test draft, and in it quick taps of attack with melee
weapons such as the baseball bat and the sledgehammer could be ignored. That is fixed here.

**With RecompLauncher**, the game keeps its saves in that launcher's folder. To bring yours,
see [saves and settings](https://github.com/pmarcus93/CaseZeroRecompForward/blob/v1.6.1/README.md#saves-and-settings).

**If you use a mod that adds zombie types**, set `CZ_ZOMBIE_HEAP_GROWTH_MB=16`, or the game
will crash. On Windows, Linux and the Steam Deck, add it as a line in `cz_defaults.env`, next
to the game's executable.

## If something goes wrong

Open an issue and attach `cz_runtime.log`, found beside the `assets` folder.
