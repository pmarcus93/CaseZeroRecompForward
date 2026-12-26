# RecompLauncher support

[RecompLauncher](https://github.com/elripalda/RecompLauncher) is another project's launcher. It
installs console ports from their GitHub releases, sets them up from the player's own copy of the
game and keeps them up to date. It learns how from **`recomplauncher.json`**, which our packagers
put in every download. The file in the repository is not read; only the one in a release is.

Its rules are in its [developer guide](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md).
Any launcher may read the same file.

## What the runtime does for it

| what | effect |
|---|---|
| `--prepare --game=FILE` | the first-run setup with no window (`runtime/host/prepare.cpp`) |
| `--play` | starts the game without our launcher; a failed start still shows a window |
| `RECOMPLAUNCHER_DATA` | the one folder everything is written to (`HostPaths::LauncherData`) |

Without them, nothing changes for a player who does not use that launcher.

**The folder.** RecompLauncher moves, backs up and removes a game as one folder, so nothing may be
written outside it. `{data}` in the file is `RECOMPLAUNCHER_DATA`:

```
{data}/assets/                 the unpacked game, the shaders, the generated menu files
{data}/saves/default/          the saves
{data}/saves/cz_settings.txt   the settings
{data}/cache/                  the pipeline caches (left out of its backups)
{data}/xenonlive/captures/     F8/F9 bug reports
{data}/cz_runtime.log          the log
{data}/kbmap.txt               the player's own key map, if they make one
```

**`--prepare`** prints `progress 0.4 Text` lines on stdout and exits with 0 when the game is ready.
A wrong file prints `wrong-input game <reason>`, which sends the player back to that choice. It runs
again after every update, sometimes without `--game`, so it skips each step whose output is current.
The unpack writes `default.xex` last, so a setup stopped halfway is never taken for a finished one.

**Why `--play` is an argument** and not implied by `RECOMPLAUNCHER=1`: that variable is also set when
the player skipped the setup, and then our own launcher is what installs the game.

## Saves from before

A player who already has saves starts without them there, because the folder is a new one. Its rules
ask ports not to copy old saves by themselves. The README says how to do it by hand.

## Checking

```
python3 tools/check_recomplauncher.py                     # against our code; release_check.sh runs it
curl -sLo schema.json https://recomplauncher.com/schema/recomplauncher.json
python3 tools/check_recomplauncher.py --schema schema.json   # and against their format
```

To try a build before it is released: RecompLauncher, Settings, Developers, turn on Developer tools,
then **Add a build** and pick the unpacked download. Its Developer tab lists any problem.

## State (2026-12-26)

- **Windows:** run from RecompLauncher 0.95 Beta 2, with the packaged build added under Developer
  tools: a wrong file was refused with our message, the setup finished (34 s; a first one took about
  80 s and that was not explained), settings changed on its page reached the game, and Play went to
  the title screen. Its Developer tab had no errors. Not tried there: gameplay, saves and backups,
  and updating from one release to the next.
- **A wrong `.iso` tag** shows beside our package in its setup window. It is what that launcher
  shows for any file with no extension, and `extensions` cannot say "none". Its file picker does
  show every file, and our label says that the file has no extension.
- **Linux and Steam Deck:** not run. It installs the AppImage, never our Steam Deck archive, so a
  Deck player gets the desktop defaults (1280x720 in a window, zombie detail 2.0) and changes them
  in its settings page.
- **Mac:** not run. Open question: whether the app still needs the `xattr` step when that launcher
  downloaded it.
- **MetalFX** has no row in its settings page, because the file cannot limit a row to one system.
  It is in the in-game settings menu.
- **Listing:** its catalogue has the original project's v1.1.3. This fork has to be submitted from
  the repository owner's account, after a release that carries the file.
