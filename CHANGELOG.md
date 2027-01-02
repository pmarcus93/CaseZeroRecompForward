# Changelog

Releases of **Case Zero Recomp Forward**, newest first.

## [Unreleased]

## [1.7.2] - 2027-01-02

For Windows, macOS, Linux and the Steam Deck.

- World Detail now also covers props such as mailboxes, bins and newspaper boxes. They used to appear at
  the same short distance whatever the setting; now they appear from up to twice as far. Nothing changes at
  the default, 1.0. Loading takes a little longer with it raised.
- Fixed: on ultrawide screens, the title screen was zoomed in and lost a quarter of its height. It now shows
  the whole picture, with more of the scene at the sides. On 16:10 screens it no longer loses its sides.
- Fixed: in cutscenes on ultrawide screens, objects popped in and out near the sides of the picture. The
  game left out what a 16:9 screen would not show.

## [1.7.1] - 2027-01-01

For Windows, macOS, Linux and the Steam Deck.

- The performance panel can now show only the frame rate, or the frame rate and its graph. Each press
  of F6 goes one step further: frame rate, with the graph, the full panel, off. The same choice is in
  the settings menu.
- Short stalls, for example on a PC that is low on memory, no longer cut the sound. The game now keeps
  a tenth of a second of sound ready, so sounds play that much later than before.
- Fixed: in long sessions, the sound could slowly fall behind until small pieces of it were skipped.
- Fixed: a fault in one sound could silence others for the rest of the session. It was found in the
  code, and no player has reported it.
- The log now says when sound dropped out, and is much shorter, so a bug report holds more of it.

## [1.7.0] - 2026-12-31

For Windows, macOS, Linux and the Steam Deck.

- A frame cap now keeps exact step with the screen. It was a tiny bit fast, so the delay grew slowly and
  then dropped back, about every two minutes at 72 fps on a 144 Hz screen. On Mac the cap also follows the
  screen's real refresh rate, which is never quite the one the system reports.
- Started from RecompLauncher, the game now reports its 12 achievements to it as you earn them, and
  RecompLauncher shows them. Achievements there are still in testing. Nothing changes if you do not use it.
- On Mac, MetalFX upscaling is off by default again. In Case West, on a 5K screen with an M4 Pro, it
  takes about 3 ms of every frame, enough to make a crowd uneven at 72 fps and 2560x1440. It works the same
  way here. If your settings were already saved, yours stays as it is: turn it off if crowds stutter, or
  keep it and choose a lower resolution.
- Fixed: the game drew the inside of objects as well as their outside, which could make some of them
  flicker.
- On 16:10 screens such as the Steam Deck's, cutscenes no longer lose a tenth of their width. They
  show the whole shot, and more above and below it.
- Fixed on Mac: X (Square) on a controller could do nothing after a click on PLAY in the launcher, or after a
  click back into the game from another app. The game still counted that mouse click as held, and the left
  mouse button is X. It lasted until the next click.
- On Mac, the app now has its own icon, the desert road at sunset that the Windows version uses.

## [1.6.1] - 2026-12-30

For Windows, macOS, Linux and the Steam Deck.

- On Mac, the performance panel (F6) now shows when each frame really reached the screen. Before, it
  could miss a dropped frame. A new line says whether late frames were the game, the graphics chip or
  the screen.
- With a frame cap on, the game reacts sooner to the controller, mouse and keyboard. On a Mac with
  an M4 Pro, the time from the game reading a press to finishing the frame that shows it went from
  about 113 to 34 ms at 30 fps, and from 57 to 15 ms at 60 fps.
- Above about 100 fps, moving a stick takes effect on the frame that reads it, instead of waiting
  for the game's next controller poll.
- On Mac, with a frame cap on, the game prepares two frames ahead instead of three. A Mac that
  cannot hold its cap may run slightly slower.
- New setting: quick camera, off by default. The original camera follows the stick more slowly at
  lower frame rates. With this on, below 60 fps it follows as quickly as at 60: at 30 fps it trails
  the stick by about 60 ms instead of 133.
- Zombie detail now starts at 1.0, the original game's level, on every system. It was 2.0 except on
  the Steam Deck. If the game has already saved your settings, yours stays as it is.
- On Mac, MetalFX upscaling is now on by default. It makes the picture sharper when the window is
  larger than the game's resolution. As above, settings already saved stay as they are.
- On ultrawide screens, cutscenes are no longer zoomed in. They now fill the screen with the whole
  height of every shot, instead of losing the top and bottom, and show more at the sides.
- The performance panel (F6) has a new look, with clearer text and a larger frame rate. The frame
  graph is now blue, and red still marks an uneven frame.
- New setting on Mac: Metal overlay, off by default. It shows Apple's own performance graph while
  you play, without restarting the game. It needs macOS 13 or later.
- New icon: a desert road at sunset. The Linux AppImage uses it, and on Windows the game's program
  file now has an icon, a name and a version number, which it did not have before.
- The Windows download includes `msvcp140_2.dll`, a Visual C++ runtime file the program needs.
- On ultrawide screens, the view no longer stretches for a moment when the camera is pushed close
  to Chuck, for example when turning around in the safe house bathroom.
- On ultrawide screens, the face of Chuck's watch is no longer squeezed.
- Fixed: the game could crash a few seconds after starting, as the main menu loads. The same fault
  could also damage the saved shader data, after which the game would not start again. Shader data
  saved by earlier versions is now replaced once, so a game that stopped starting should work again.

## [1.5.1] - 2026-12-27

For Windows, macOS, Linux and the Steam Deck.

- PlayStation 4 and PlayStation 5 controllers now vibrate over Bluetooth, not only over USB.
- The game's page in RecompLauncher now lists what your computer needs to run it.

## [1.5.0] - 2026-12-26

For Windows, macOS, Linux and the Steam Deck.

- The project's page is now
  [pmarcus93/CaseZeroRecompForward](https://github.com/pmarcus93/CaseZeroRecompForward), so it is
  not mistaken for the original project's. Old links still work.
- The downloads now work with [RecompLauncher](https://recomplauncher.com): it can check your game
  package, set the game up, change its settings and start it. Started from there, the game keeps
  its saves and settings in that launcher's folder, so saves you already have must be
  [copied by hand](https://github.com/pmarcus93/CaseZeroRecompForward/blob/master/docs/install.md#saves-and-settings).
  A new setup there starts full screen at 1080p and 60 fps with VSync, or at 1280x800 on a Steam
  Deck. This was tested on Windows and, up to the title screen, on a Mac, and not yet in that
  launcher on Linux or a Deck.

## [1.4.1] - 2026-12-26

### Shorter hitches

Measured on a Mac with an M4 Pro at 30 fps.

- When the game waits for the renderer, for example as the pause menu or the map opens: from about
  65 ms to between 5 and 14 ms. It needs VSync, a frame cap and a display driver that accepts exact
  frame times.
- When the game sets up or removes many objects with sounds. Each answer from its audio thread took
  up to 10 ms, and now comes at once.
- When the main menu and the game world first appear: from 67 to 50 ms for the menu, and from 58 to
  between 42 and 50 ms for the world.

### Picture

- The crowbar no longer shows bands of white, black or another object's colours after you have
  played for a while. Other objects could be affected in the same way.

### Memory

- Textures from places you have left no longer pile up in graphics memory. They grew to 2 GB after
  an hour and a half of play; the game now frees the oldest ones past 512 MB.
- The game no longer keeps a copy of every small texture it has ever shown, which took 1 GB of
  memory and disk on one PC. The old file is deleted the first time you start this version.
- There is 8 MB more for loading the world around you, and 8 MB more for its textures. Loading the
  main street left only 1.3 MB of the first free, and the game crashes when that runs out.
- Mods that add zombie types used that 16 MB, and now crash the game unless you set
  `CZ_ZOMBIE_HEAP_GROWTH_MB=16`.

## [1.4.0] - 2026-12-26

For Windows, macOS, Linux and the Steam Deck.

### Display and frame pacing

- Less input delay when the frame cap is below the screen's refresh rate, most of all at 30 fps.
  A finished frame no longer waits longer than it needs to. On the Mac at the title screen,
  fullscreen with a 30 fps cap, that wait went from 44 to 21 ms.

### Sound

- Windows: connecting a DualSense or DualShock 4 with a USB cable no longer silences the game.
  Windows treats the controller as a speaker and can send all sound to it. The game now keeps
  playing through your computer's own output, and your Windows sound settings are not changed.

### Performance panel

- Three new rows in the settings menu's Game tab. **Panel position** puts the panel in any
  corner. **Panel layout** shows the readings under the graph or beside it. **Panel opacity**
  (50%, 70% or 100%) lets the game show through its background.

### Menus

- All platforms: the prompt to change the storage device is gone from the file selection screen and
  from Help & Options. There is only one place for saves here, so it had nothing to change.
- All platforms: Leaderboards and Achievements are gone from the pause menu, as they already were
  from the main menu. One needs an online service and the other a screen that only an Xbox 360
  has, so neither did anything here.

## [1.3.0] - 2026-12-24

For Windows, macOS, Linux and the Steam Deck. The Linux and Steam Deck builds passed automated
checks but had not been played when this version came out.

### Performance

- All platforms: the busiest crowds run faster, because the two threads that handle the game's
  graphics commands do less repeated work. On the Windows laptop a crowd frame went from 13.1
  to 12.1 ms, or from 20.4 to 19.3 ms in its power-saving mode.
- Windows: the game's own code runs faster, because the compiler may now optimise how it reads
  and writes memory. A crowd frame went from 11.9 to 11.4 ms, or from 19.6 to 18.4 ms in
  power-saving mode.

### Controls

- **Controller layout**, a new row in the settings menu's Game tab: Auto, Xbox, PlayStation or
  Nintendo. Auto follows the controller that is plugged in and names it, and the game's prompts
  show its buttons.
- Every controller is now read by the position of its buttons. A Nintendo Switch Pro controller
  used to go by the letters, which put attack on the top button.
- The left stick moves through the in-game settings, as it does in the launcher.
- When a controller disconnects, another one that is already connected takes over.
- Closing the in-game settings with B no longer closes the Help & Options menu behind them too.

### Performance panel

- **Performance panel**, a new row in the settings menu's Game tab, on every platform. It adds
  CPU load, GPU load, memory and the time each part of the game takes to the frame graph that F6
  already showed. On a Mac or an iPad it also says how hot the system is. F6 turns it on and
  off too, and the choice is now remembered.

### Fixed

- The in-game settings menu is centred on screens taller than 16:9, such as a MacBook's. It
  used to sit to the right.

## [1.2.0] - 2026-12-22

The first release of Case Zero Recomp Forward: everything since v1.1.3. It is for Windows and
macOS; Linux and Steam Deck downloads will follow once this version has been tested there.

### Highlights

- **Faster crowds.** On the Windows laptop, drawing the scene once instead of twice took a
  crowd frame from 16.6 to 12.8 ms. On the Mac, preparing Metal
  commands on another thread, and a third frame ahead, took one from about 12 to about 8 ms.
- **Smoother motion.** Frames are timed to the screen's refresh, and the frame cap offers
  only rates your screen can show evenly.
- **The freeze on Apple Silicon is fixed.**
- **Chuck no longer smears** when the camera is close to him.
- **MetalFX upscaling and sharp Retina rendering** on Macs.
- **A new launcher and settings menu**, with mouse support and a guided install.

### Performance

- The console drew the scene in two halves, and the port repeated the work for each. It now
  draws it once. The Mac gains less: about 0.3 ms.
- Windows: the thread that reads the game's graphics commands no longer oversleeps. 20.0 to
  17.4 ms with a 75 fps cap.
- Windows: a frame that just misses the frame cap is shown at once instead of waiting for the
  next step. The slowest 1% of frames went from 21.0 to 17.3 ms.
- Windows: no more uneven frame rate on laptop processors with four or fewer performance
  cores. The slowest 1% went from 28-37 to 22-23 ms.
- macOS: Metal commands are encoded on another thread, and three frames are prepared at a
  time instead of two. The third adds up to one frame of input delay.
- macOS: waiting for the graphics no longer keeps a processor core busy, and about 1 GB less
  memory is used.
- All platforms: the game's own translated code is leaner. On the Mac its two main threads
  use 24% and 34% less processor time from the largest step of that work.
- All platforms: textures load on background threads, and each draw costs less.

### Display and frame pacing

- Frames are timed to the display wherever the graphics driver allows it, at caps that do
  not divide the refresh rate too. On a 144 Hz screen capped at 60 fps, uneven frames went
  from about 29% to 3%.
- The frame cap lists only rates that divide your screen's refresh rate. A saved cap that
  does not fit runs at the nearest one that does: 60 on a 144 Hz screen becomes 48. Your
  saved choice is kept for other screens.
- Changing the frame cap in the menu no longer leaves the pacing uneven until a restart.
- **F6** shows a live graph of frame pacing.
- The game opens on the screen its launcher was on.
- A saved resolution too large for the screen runs as the largest one that fits.

### Launcher and settings

- The launcher and the in-game settings show the same settings, in three tabs, and both take
  keyboard, controller and mouse.
- **Install the Game** opens a file window. You can also drop the package, or a folder that
  holds it, on the launcher. It accepts only this game and says why when it refuses a file.
- Exposure, which got darker as its number rose, is now Brightness. Your setting carries over.
- One press no longer moves a setting twice.
- If the game cannot start, a window says why.
- The launcher is sharp on high-resolution screens.

### macOS

- **MetalFX upscaling**: choose a lower resolution and have it upscaled to the window.
- The game draws at the full resolution of Retina and other high-density screens.
- Turning VSync off now works.
- The resolution list has the usual sizes, and the display modes are Window and Fullscreen.
- The app always uses the graphics driver inside it, so drivers installed with Homebrew no
  longer stop it from starting.
- Clicking the title bar no longer makes the window jump.
- If the graphics cannot start, the message gives advice for a Mac instead of telling you to
  update an AMD, Intel or NVIDIA driver.

### Fixed

- Apple Silicon: the game froze after a while, often when left idle.
- Chuck smeared across the screen when the camera was close to him. The cause was a rounding
  error in the translated code.
- 87 of the game's functions stopped one step short of their end after translation, including
  the one that clears memory.
- A crash at very high frame rates, seen on macOS.
- Held items could show another object's texture. Two causes are fixed, but nobody has yet
  confirmed it in play.

### Changed

- The project is now called **Case Zero Recomp Forward**. Downloads and folders are named
  `CaseZeroRecompForward`. The game's executable is still `cz_runtime`, and saves and
  settings stay where they were.
- The Mac app needs macOS 15 or later.
- The launcher, the first line of `cz_runtime.log` and `--diag` show the version.
- There are no plans to implement online functionality in this project. Online co-op stays
  with the original v1.1.3, and Join Co-op Game and Leaderboards are gone from the main menu.
- Achievements is gone from the main menu too. It opened a screen that only an Xbox 360 has,
  so it did nothing here.
- F9 bug reports are now for this project's GitHub issues.

## 1.1.3 and earlier

Released by wivi514. See the
[original releases](https://github.com/wivi514/Dead_Rising_2_Case_Zero_Xenon_Recomp/releases).
