# Final state — the project ended at v1.1.3 (2026-10-14)

The maintainer stopped working on this port after v1.1.3: *"I won't work on this project
anymore so 1.1.3 is the official last update from me."* This file is the hand-off for
anyone who picks it up. It says what was shipped, what is open (with where each open
item's record lives), what you need in order to build, and what will not exist for you
any more. Everything else in `docs/` is the working record that this file points into.

## 0. Fork state (December 2026)

This repository is now **Case Zero Recomp Forward** (`pmarcus93/CaseZeroRecompForward`), a fork
of the original port. Until 2026-12-26 it kept the original's repository name,
`Dead_Rising_2_Case_Zero_Xenon_Recomp`; GitHub redirects the old links. Its
releases continue the numbering at v1.2.0: `CHANGELOG.md` is what each one brings,
`releasing.md` how one is made, and the `VERSION` file the current number.
`docs/macos-build-setup.md` is the per-change record with every measurement, and
`docs/open-items.md` opens with the audited list of what is still open.

What changed since v1.1.3:

- **The macOS idle freeze (open item 0zk) is fixed** (`e9e0766`). The pump walked the
  ring to the write-pointer mirror, which is safe only under x86 TSO; on arm64 it now
  reads CP_RB_WPTR with an acquire.
- **macOS frame time.** The fence wait parks on `os_sync_wait_on_address`; MoltenVK
  encodes on its own queue; three frames in flight; parallel-record chunks of 2048; the
  frame command buffer resets on a helper thread; the stream store mirror is off on
  unified memory. On an M4 Pro the crowd runs at ~8 ms a frame (see
  `perf-plan-macos-cz-draw.md` for the cz-draw items).
- **macOS presentation and settings.** VSync off presents IMMEDIATE; a high-DPI window;
  MetalFX spatial upscaling (a settings row, OFF / ON); present pacing at a capped frame
  rate; a standard resolution list; WINDOW and FULLSCREEN display modes; a MAC SETTINGS
  panel (since folded into the shared settings tabs); the `.app` loads only its own MoltenVK.
- **All platforms.** The recompiler keeps non-argument and non-volatile registers as
  locals (`register-locals.md`), and `skip_lr` is on too: XenonRecomp patch 0018 keeps
  caller identity only for the eight behavioural hook targets in `config/caller_lr.toml`
  (plus their tail-call closure and every `bctrl`); diagnostic reads print `n/a` under
  skip_lr instead of a stale caller; XenonRecomp patch 0016 emits a function's fall-through
  as a tail call, closing open item 0zm (memset's last bytes); the launcher and progress
  window draw at the display's pixel density and the game opens on the launcher's
  display; the settings panel no longer steps twice on one press; the fall guard reads
  the clock on 1 firing in 64; the mouse camera captures the right object;
  `CZ_SETTINGS_FILE` selects another settings file.
- **Issue #21 (a held crowbar showing other objects' textures), cause found and fixed
  2026-12-26.** Played on Windows for about four minutes with the fix on: 35 textures met the
  case, all were rebuilt, and no wrong crowbar was reported. A longer session is owed. A texture that reuses a heap address with the same size and
  format is refreshed into the existing image, and the refresh wrote only the levels the new
  texture decoded. The crowbar's colour map decodes one level (it is mostly black background,
  which our "mostly empty" test takes for the end of the chain), so in an eight-level image
  the other seven stayed the previous owner's. Six F9 captures show the held crowbar sampling
  such an image, in white, black and orange bands; its real texture is plain red. The image is
  now rebuilt when the chain's length changes (`CZ_VK_NO_LEVEL_REBUILD=1` the control,
  `CZ_VK_TEX_FORCE_REUSE=1` the forced case, gotcha 651). Two earlier fixes for the same
  report stay, though neither was its cause here: a failed texture build no longer hands a live bindless slot to the
  next texture (`CZ_VK_NO_TEX_LRU=1` is the slot-recycling control), and a
  block-compressed fetch is never served from a resolve snapshot
  (`CZ_VK_SNAPSHOT_ANY_FORMAT=1` the control). `instruments.md` has both records.
- **Present pacing on every platform** (`present-pacing.md`): `VK_EXT_present_timing`
  first, else `VK_GOOGLE_display_timing`; a cap that does not divide the refresh rate
  (60 fps on 75 or 144 Hz) gets a fixed cadence instead of standing down. Since v1.4.0 a frame
  is held only as long as it needs, which cuts the input delay at low caps (§9 there). On macOS
  the performance panel reads Metal's own display times and names whether a late frame was the
  game's, the GPU's or the screen's (§10). The cadence was measured on Windows and the shorter
  delay on macOS. Owed: the shorter delay on Windows (its relative form is only simulated), Linux
  and the iPad, and a 75 Hz display.
- **Launcher and settings panel, all platforms** (`settings-menu.md`): one list of rows in
  three tabs for both, the mouse in the panel, an install from a file window or a dropped
  folder, the launcher at the display's scale on Windows, and a message box when the game
  cannot start. EXPOSURE became BRIGHTNESS. Used by hand on Windows and macOS; Linux and the
  Deck are owed.
- **The main menu** is START GAME, HELP & OPTIONS and EXIT GAME. JOIN CO-OP GAME,
  LEADERBOARDS and ACHIEVEMENTS are gone (`coop-plan.md`, "The menu row, removed"). Since
  v1.4.0 the last two are gone from the pause menu too (`tools/patch_pause_menu.py`), and so
  are the prompts to select a storage device (`CZ_STORAGE_DEVICE_BUTTON=1` shows them). No
  online functionality is planned. The co-op items in §3 stay as the original left them.
- **The performance panel** (v1.3.0; its corner, layout and opacity in v1.4.0): the frame graph
  with CPU, GPU, memory and heat readings, a settings row and F6 (`instruments.md`).
- **Controller layouts** (v1.3.0): buttons are read by position, and the prompts match an Xbox,
  PlayStation or Nintendo pad (`settings-menu.md`).
- **Shorter hitches** (v1.4.1): the game's waits for the renderer (`idle-wait.md`) and the audio
  thread (`audio-wait.md`), and the first frames of the menu and the world
  (`first-world-frame.md`). Measured on macOS.
- **Memory in long sessions** (v1.4.1, issue #54): textures are limited to 512 MB
  (`CZ_VK_TEX_LIMIT_MB`), the golden texture store is off, and the streaming world heap has
  8 MB more. Checked on Windows, in sessions of up to 24 minutes. Owed: an hour or more, macOS,
  Linux and the Deck.
- **RecompLauncher** (v1.5.0, `recomplauncher.md`): another project's launcher can set the game up and
  start it. Tested on Windows and, up to the title screen, on a Mac.
- **PlayStation controllers vibrate over Bluetooth** (v1.5.1; `SDL_JOYSTICK_HIDAPI_PS4_RUMBLE` in
  `instruments.md`). Tested with a DualSense on Windows. Owed: a DualShock 4, macOS, Linux and
  the Deck.
- **Shorter input delay under a frame cap, quick camera, and fresh sticks above 100 fps**
  (v1.6.1; `input-latency.md`). Measured on macOS only. Owed: Windows, Linux, the
  Deck, and a machine that cannot hold its cap.
- **Ultrawide cutscenes, the watch face and the camera in tight spaces** (v1.6.1).
  Checked on macOS at 21:9, with two of the cutscenes. Owed: the other cutscenes, Windows and Linux.
- **The performance panel is drawn with Dear ImGui**, and so is a live tuning panel for development
  (v1.6.1, `live-panel.md`).
- **The crash as the main menu loads** (v1.6.1; `guard-pool-claims.md`): a
  guard-pool worker could write past its result array, sometimes damaging the saved pipeline cache
  so later starts failed. Job claims now carry the list's number, and a saved cache without the
  new stamp is replaced once.
- **The frame cap keeps exact step with the display** (v1.7.0; `present-pacing.md` §12). Checked on
  macOS and simulated. Owed: play, a 75 Hz display, and a real Windows or Linux PC.
- **Culling** (v1.7.0): each draw skips the side the title names, so an object's inside no longer
  shows through its outside. `CZ_VK_NO_CULL=1` draws both.
- **Cutscenes at 16:10** keep their whole width (v1.7.0). Owed: a Steam Deck.
- **Achievements in RecompLauncher** (v1.7.0; `recomplauncher.md`). Tested on a Mac. Owed: Windows,
  Linux and the Deck.
- **MetalFX is off by default again**, and the macOS app has its own icon (v1.7.0).
- **100 ms of sound is kept ready**, so short stalls are not heard, and the log says when sound
  dropped out (v1.7.1; `audio-reserve.md`).
- **The performance panel has three sizes** (v1.7.1; `instruments.md`): F6 steps through the frame
  rate, the frame rate with its graph, the full panel, and off.
- **World Detail covers props too** (v1.7.2; `lod-and-quality-options.md` §5), at most at twice their distance.
  Owed: pop-in is still constant for a player at 4.0.
- **The title screen is framed like a cutscene off 16:9**, and cutscenes are culled to what the screen shows
  (v1.7.2; `instruments.md`, `CZ_VK_NO_CINE_FRAMING` and `CZ_NO_CINE_CULL`).
- **An experimental iPad build**, with no download (`ipad.md`).
- **The tiled scene is drawn once** (`tile-once.md`), and `vmaddfp` rounds once, which fixed
  Chuck's motion-blur smear (item 0ac, gotcha 645).
- **Releases:** one procedure for every platform (`releasing.md`). The macOS package is built
  for macOS 15 with `tools/release_build_macos.sh`; the first one was stamped for the build
  machine's own version (gotcha 647).
- **Windows build:** XenonRecomp must be configured with the DLL C runtime
  (`windows-build-setup.md`). The Windows download bundles `msvcp140_2.dll`, and the program now
  has an icon, name and version number; the Linux AppImage uses the new icon.
- **Docs:** 163 superseded hand-offs and executed plans moved to `docs/archive/`;
  `CLAUDE.md` was rewritten as a short guide.

**v1.6.0 was never released.** It was tagged on 2026-12-28 (`56cb188`) and its GitHub release
stayed a draft. On 2026-12-29 the draft release and the tag (remote and local) were deleted and
its `CHANGELOG.md` entries moved back to `Unreleased`. Builds from that tag made the title's
button-sample clock run fast, so quick taps of X failed with many melee weapons
(`input-latency.md` §1). That regression never shipped in a release; its fix and the changes
v1.6.0 carried ship in v1.6.1, whose changelog section holds them all.

Changes to §3 below: the macOS freeze is closed; the M1 frame rate was never
re-measured (the fork's hardware is an M4 Pro).

## 1. What shipped

**v1.1.3 is the last release.** Tag `v1.1.3` = `b3895ad` (WORLD DETAIL default rebuild).
Five downloads plus
`SHA256SUMS`; `docs/release-notes-v1.1.3.md` has the text, the hashes and the gate
record.

| download | built from | how |
|---|---|---|
| `CaseZeroRecomp-linux-x86_64.tar.zst` / `.AppImage` | `b3895ad` (rebuilt 2026-10-14) | `tools/release_build_oldbase.sh` (Ubuntu 22.04 container, glibc 2.35 floor), `tools/release_package_appimage.sh` |
| `CaseZeroRecomp-steamdeck-x86_64.tar.gz` | `a0e4f35` | `tools/release_build_steamdeck.sh` (`CZ_DECK`: no launcher, 1280x800, detail settings at 1.0) |
| `CaseZeroRecomp-windows-x86_64.zip` | `b3895ad` (rebuilt 2026-10-14) | `tools/release_package_windows.ps1` on Windows, `docs/windows-build-setup.md` |
| `CaseZeroRecomp-macos-arm64.zip` | `b3895ad` (rebuilt 2026-10-14) | `tools/release_package_macos.sh` on an Apple Silicon Mac, `docs/macos-build-setup.md` |

The Steam Deck artifact was not rebuilt: its WORLD DETAIL default was already 1.0.

**The state of the game:** completable start to finish, solo and in two-player online
co-op (XenonLive), on Windows and Linux; the Steam Deck build and the macOS build are
the least tested. 60 fps, level cap 50 with all fifteen skills, the PC options screen,
ultrawide, keyboard and mouse, MSAA, the three v1.1.3 detail settings.

## 2. What you need to build it

1. **Your own copy of the game** (the 825 MB XBLA package). Nothing in this repository
   is game data; see `README.md`.
2. **The patched recompilers.** `patches/README.md`: the 16 XenonRecomp and 23
   XenosRecomp patches, exported from the maintainer's checkouts, with the upstream base
   commit each applies to. Without them the generated code and the shaders are wrong.
   (After v1.1.3, on the fork, 2026-12-20: XenonRecomp patch 0017 makes `vmaddfp` /
   `vnmsubfp` round once, fixing Chuck's motion-blur smear, open item 0ac; 2026-12-21:
   patch 0018 adds skip_lr's targeted caller-LR channel for hooks. There are now 18
   XenonRecomp patches; v1.1.3 was built with the first 16.)
3. **XenonLive and XenonLive_Launcher** (both public: `wivi514/XenonLive`,
   `wivi514/XenonLive_Launcher`), cloned beside this repository. `runtime/CMakeLists.txt`
   requires the XenonLive checkout at configure time; the launcher repo supplies the
   in-game overlay. v1.1.3 was built with `134d49b` / `e59d3ed`. (The CI workflow still
   clones XenonLive over a deploy key and its comments call it private; that predates
   the repository going public.)
4. Then the build order in `CLAUDE.md` (Commands): unpack, `ppc/` from
   `config/CaseZero.toml`, the shader cache (the runtime builds it itself on first run),
   cmake.

## 3. What is open

Ordered roughly by how often a player would notice. Each line points at the record; read
that before re-deriving anything, and read `docs/gotchas.md` before believing any
number.

| item | state | record |
|---|---|---|
| ~~macOS freezes after ~15 min left idle~~; ~40 fps on an M1 | **freeze fixed (`e9e0766`, 2026-10-19), in v1.2.0**; the M1 frame rate was never re-measured (an M4 Pro runs the crowd at ~8 ms) | `open-items.md` 0zk, `macos-build-setup.md`, issue #7 |
| macOS is not notarised | players must run `xattr -dr com.apple.quarantine` once, or the app is translocated and cannot find `assets/` | `release-notes-v1.1.3.md`, `release-plan.md` C.4, issue #8 |
| the "LAS VEGAS 46" sign shows holes while the camera moves | parked; 11 arms refuted; next step a draw-ID F9 of a bad frame | `las-vegas-sign-holes.md`, `open-items.md` 0zj, issue #6 |
| rooftop props / sign lettering pop at streaming boundaries | props follow WORLD DETAIL since 2027-01-02; the lettering is not reproduced | `lod-and-quality-options.md` §5, `open-items.md` 0zi, GitHub issue #5 |
| Chuck blinks off and back on the motorcycle during the military escape | reported by eye 2026-10-14, not investigated; solo vs co-op unknown | GitHub issue #3 |
| speedrun block: updates 1-2 s late; never updates on the co-op client (host untested) | reported by a runner 2026-10-14, not investigated | GitHub issue #4, `speedrun-block.md` |
| highlight brightness measures ~half what the engine expects | open | `lighting-plan-part120.md`, `phase5-notes.md` §6fc/§6fe, issue #9 |
| performance: the renderer thread `cz-draw` is the frame's bound (~10 ms at a crowd) | a to-do list, ordered | `perf-plan-part122.md` §7 = GitHub issue #2 |
| the texture memo + scoped zero bundle (ON since `1b14044`) never had its 10-minute soak | owed; `CZ_VK_NO_TEXMEMO=1` / `CZ_VK_FULL_SHARED_ZERO=1` are the first bisection for any wrong texture or wrong vertices | `perf-plan-part122.md`, issue #10 |
| co-op: a guest who arrives dressed but unloaded is repaired after the fact; nothing upstream asks for his files | backstop shipped, cure open | `coop-plan.md` Part 13, `open-items.md` 0ze, issue #11 |
| co-op: joining a friend through the title's own path | parked, two title bugs deep | `coop-plan.md` Part 7, `open-items.md` 0zb, issue #12 |
| the pawnshop wheel respawns after being taken | happens in single player too; believed the title's own, unchecked on a real 360 | `archive/coop-part14-kickoff.md` §1, issue #13 |
| loud audio after ~40 minutes (one player report) | parked | `open-items.md` 0za, issue #14 |
| 21:9: the slot machines are pillarboxed (16:9 with black side bars) | reported by eye 2026-10-14, not investigated. The watch screen, reported with them, was fixed on 2026-12-28: it is drawn into a square target that the wide patch must leave alone (`CZ_VK_WIDE_ALL_TARGETS=1` is the control). The slot machines may share the cause; not checked | issue #18 |
| 21:9 HUD anchoring | parked on branch `hud-anchor-wip` | that branch (on GitHub), issue #15 |
| a shadow-distance option; RT shadows | parked | `shadow-distance-investigation.md`, issue #16; `open-items.md` 0v, issue #17 |

## 4. What will not exist for you

- **The maintainer's machines.** `ssh czwin` (Windows build laptop), `ssh czmac` (the
  M1), `ssh czamd` (an AMD test PC) appear throughout the docs; they were personal
  hardware. The runbooks still say exactly what each needed.
- **The operator.** Most picture and co-op verdicts in this record were the
  maintainer playing the game ("operator-verified"). Headless instruments exist for a
  lot, but the docs are explicit wherever only a human eye settled something.
- **Case West.** `CLAUDE.md` says Dead Rising 2: Case West was planned next on the same
  engine. It will not be done by this maintainer. `docs/reusability.md` is what would
  transfer.

## 5. Housekeeping left as it was

- Commit `5117597` pushed ~233 MB of `dist-steamdeck` build output into this public
  repository's history. It was untracked in `8917e8e`; removing the blobs needs a
  history rewrite, which was the maintainer's call and was not made.
- `CLAUDE.md` was the development journal (154 KB); on 2026-12-19 it was rewritten as a
  short project guide, and the journal's per-session record is `port-history.md`. The
  numbered ledgers (`xenia-capture-analysis.md`, `gotchas.md`) and `open-items.md` are
  the parts worth reading first.
