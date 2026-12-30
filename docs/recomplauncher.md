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
{data}/saves/recomp_achievements.txt   the achievements earned so far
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

## Achievements

`runtime/host/recomp_achievements.cpp` tells RecompLauncher which of the title's 12 achievements (ids
63 to 74) were earned, through its library (`runtime/thirdparty/rl_achievements`). It hides nothing and
draws nothing: the launcher shows the notification, and reads the names and scores from the player's copy.

- **Where they come from:** the title's own `XUserWriteAchievements` (`kernel/imports.cpp`).
- **The title repeats itself.** It remembers what it wrote only until it exits: `sub_825C3EB8` looks in a
  list in memory that `sub_825C3F80` fills. After a restart an old achievement is written again when its
  condition is next checked. The launcher recognises an old one only in the first 10 seconds after a load,
  so a later one would count as Ranked. We keep the earned ids in `{data}/saves/recomp_achievements.txt`,
  and after a load a known one is sent as `earlier`.
- **Not covered:** a save from before this existed has no such record, so its old achievements can count as
  Ranked once, if the title writes them more than 10 seconds after the load.
- **Casual, not Ranked:** a session with the debug menu, debug flags, the live panel, the debug AI or
  scripted presses.
- **Off** unless `RL_SESSION`, `RECOMPLAUNCHER_DATA` or `RL_ACH_TEST` is set.

**Tested on a Mac (2026-12-30)**, RecompLauncher 0.95 Beta 3 with this build added under Developer tools:
building a combo weapon was recorded there as Ranked and synced. Its notification was not seen. The game
was in fullscreen, which on a Mac is a separate Space, and the launcher's code does not ask macOS to show
its notification there; that this is the cause was not confirmed. Loading a save was tried only against a
stand-in launcher. Not run on Windows, Linux or a Steam Deck.

To check it: `recomp_achievements_test`, or start the game with `RL_ACH_TEST=1`, which writes each message
to `rl_achievements_test.log` instead of a launcher.

## Default settings

A start with `RECOMPLAUNCHER_DATA` has defaults of its own (`Settings_UseLauncherDefaults`), because
that launcher is also a TV and handheld front end, where a 1280x720 window with no cap is a poor
first start. `--prepare` writes them when there is no settings file. A saved setting always wins, so
an update never changes one.

| setting | our own downloads | PC and Mac | Steam Deck |
|---|---|---|---|
| display mode | window | fullscreen (a Mac has one full screen, stored as borderless) | borderless |
| resolution | 1280x720 | 1920x1080 | 1280x800 |
| frame cap | off | 60 | 60 |
| VSync | off | on | on |
| MSAA | 2x | off | off |
| shadow bias | 0.25 | 1.00 (the game's own) | 1.00 |
| zombie detail | 1.0 | 1.0 | 1.0 |

They are in the runtime because the manifest's `new` block has one set for every system, and one
Linux download serves the Deck too. A Deck is recognised by its firmware's product name, `Jupiter`
or `Galileo`, or by Steam's `SteamDeck=1`. The manifest's `defaults` repeat the PC column, for the
settings page before the setup has run: change both together.

## System requirements

The manifest's `system` repeats what the README's "How to install" says, and nothing more: their
guide forbids guessed values. Processor (outside the Mac), memory and a recommended PC are left out
because the README states none. Change both together.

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
then **Add a build** and pick the unpacked download. Its Developer tab lists any problem. The
Developers page shows only for an account that RecompLauncher has verified as a developer, or when
such a build was added before.

Without it, test a published release: Library, **Add a Recomp**, and paste this repository's link.
That button is hidden while the Library is empty, and adding any game from its catalogue brings it
back. Two traps:

- **Do not use "Bring Your Recomps" for an unpacked Mac build.** It offers to link the folder to the
  original project's entry. Without that link, it records `Contents/MacOS` inside the app as the
  game's folder, and never finds `recomplauncher.json`.
- **"Free up space"** on the game's settings page moves the player's own package to the Trash.

On each system, with a build that was not set up before:

1. The Developer tab shows no error.
2. A wrong file is refused with our message, and the real package sets up.
3. The settings page shows the defaults above, and a change there reaches the game.
4. Play goes straight to the game. A save made there loads after a restart.
5. Nothing new is outside the game's folder: no `Dead Rising 2 Case Zero` folder in the usual places
   (README, Saves and settings), nor a new pipeline cache.
6. Mac: the app opens with no security message. Do this one with a build that the launcher
   downloaded, because adding a folder does not test it.
7. Steam Deck: the settings page shows 1280 x 800 and zombie detail 1.0, in desktop and in game mode.

## State (2026-12-27)

- **Checked again on 2026-12-27** against their `ADD-SUPPORT.md` and schema of that day. All five
  v1.5.0 downloads carry the same `recomplauncher.json` as the repository, the AppImage at its root.
  The published Windows program refuses a missing and a wrong file as documented. The runtime has
  no update check to turn off. Missing were the stated system requirements and the README badge;
  both were added after v1.5.0, so the requirements reach players with v1.5.1.

- **Windows:** run from RecompLauncher 0.95 Beta 2, with the packaged build added under Developer
  tools: a wrong file was refused with our message, the setup finished (34 s; a first one took about
  80 s and that was not explained), settings changed on its page reached the game, and Play went to
  the title screen. Its Developer tab had no errors. Saving and loading in a game started from it
  work. Not tried there: its save backups, and updating from one release to the next.
- **A wrong `.iso` tag** shows beside our package in its setup window. It is what that launcher
  shows for any file with no extension, and `extensions` cannot say "none". Its file picker does
  show every file, and our label says that the file has no extension.
- **Linux and Steam Deck:** not run. It installs the AppImage, never our Steam Deck archive, so a
  Deck's defaults (above) come from recognising it at run time. That was checked only with
  `SteamDeck=1` on Windows, not on a Deck, and whether a Deck holds 60 fps in crowds is unknown.
- **Mac:** run from RecompLauncher 0.95 Beta 2 with the published v1.5.0, added by this repository's
  link. It downloaded the Mac zip, set the game up from the real package in under a minute, and Play
  went to the title screen at the 30 fps set for the test. Window mode and the frame cap, changed on
  its settings page, reached the game. The app opened with no security message: the download carries
  no quarantine mark, so the `xattr` step is not needed there. A build copied to the Mac by hand can
  still need it. The saves folder our own downloads use was not touched. A wrong file was refused
  with our message by `--prepare` in a terminal, not tried in its window. Not tried there: playing
  past the title screen, saving and loading, a controller, its save backups, and its Developer tab.
- **MetalFX** has no row in its settings page, because the file cannot limit a row to one system.
  It is in the in-game settings menu, and on by default on a Mac from v1.6.1 (v1.6.0 was never
  published).
- **Listing:** its catalogue has the original project's v1.1.3. This fork has to be submitted from
  the repository owner's account, after a release that carries the file. Until then the README badge
  links to their home page; once listed, point it at `https://recomplauncher.com/game/<our id>`.
