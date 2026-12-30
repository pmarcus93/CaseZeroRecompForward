# Fixed and settled issues

One-line index of the items that used to sit in [`open-items.md`](open-items.md) after they
were fixed, superseded or measured and settled. Full histories, retractions and control
arms are in [`archive/open-items-history.md`](archive/open-items-history.md); links below go
to the exact historical entry.

The current open backlog is [`open-items.md`](open-items.md). Player-visible changes by
release are in [`../CHANGELOG.md`](../CHANGELOG.md).

## Fixed

| id | issue | resolution | full record |
|---|---|---|---|
| 0zm | 87 recompiled functions fell off their end, including memset | XenonRecomp patch 0016 turns fall-throughs into tail calls; config sizes and memset's bound fixed; hazard gate added | [0zm](archive/open-items-history.md#item-0zm) |
| 0zl | thin-overhang shadows appeared only up close | Shadow Bias setting scales the title's per-cascade bias (default 0.25) | [0zl](archive/open-items-history.md#item-0zl) |
| 0zh | zombies stayed on the far model until Chuck was nearly touching them | Zombie Detail setting shipped in v1.1.3 | [0zh](archive/open-items-history.md#item-0zh) |
| 0zg | saves made before overlay v7 read as damaged | CoopOnly spawn actions serialize zero bytes; v6 saves load again (`a3ade42`) | [0zg](archive/open-items-history.md#item-0zg) |
| 0zf | close-range zombies changed head/headwear at the LOD swap | zombie variant names mapped to the classifier's expected form (`78632f1`) | [0zf](archive/open-items-history.md#item-0zf) |
| 0zd | speedrun block's cutscene-name decode was unverified for heap strings | both inline and heap branches verified across a completed playthrough | [0zd](archive/open-items-history.md#item-0zd) |
| 0zk(a) | macOS froze after being left idle for ~15 minutes | pump reads `CP_RB_WPTR` with an arm64 acquire (`e9e0766`), shipped in v1.2.0 | [0zk](archive/open-items-history.md#item-0zk) |
| 0z(a) | Windows release needed `timeBeginPeriod(1)` | shipped in the v1.1.0 Windows leg and every later Windows build | [0z(a)](archive/open-items-history.md#item-0z-a) |
| 0za #1 | gas-station roof rendered wrong | deck skip keyed on shader and its 32x32 DXT1 (`b37f8f7`), operator-verified | [0za](archive/open-items-history.md#item-0za) |
| 0za #2 | Chuck's hair flickered at the nape | per-component vertex tracking removed the one-ulp depth disagreement (gotcha 630), shipped in v1.1.3 | [0za](archive/open-items-history.md#item-0za) |
| 0za #3 | near actors shaded differently on the two screen halves | tile replay shader restore plus Clear(Z) EDRAM tile offset (`3aee6a0`, `60c887f`) | [0za](archive/open-items-history.md#item-0za) |
| 0za #4 | PP leaderboard showed "not synced" | stats flush timer shortened from 360 s to 2 s (`8f23fb6`) | [0za](archive/open-items-history.md#item-0za) |
| 0za #6 | French pad struggle prompt said MASH | string lookup follows the loaded language bank (`898e35d`) | [0za](archive/open-items-history.md#item-0za) |
| 0aa #1 | controller vibration was not implemented | `XamInputSetState_x` drives `Host_PadRumble` / `SDL_GameControllerRumble`; tick driven at 30 Hz (part 108) | [0aa #1](archive/open-items-history.md#item-0aa-1) |
| 0aa #2 | mouse wheel took two notches to change inventory | keyboard feed carries the release to the next tick (gotcha 538) | [0aa #2](archive/open-items-history.md#item-0aa-2) |
| 0aa #3 | QTE final input was refused on keyboard | key map now follows the on-screen prompt art (gotcha 539) | [0aa #3](archive/open-items-history.md#item-0aa-3) |
| 0aa #6 | "constant, regular stuttering" was blamed on XMA decoding | priced and closed: decoder is not a stutter source; warning spam silenced (part 108) | [0aa #6](archive/open-items-history.md#item-0aa-6) |
| 0ac | Chuck stretched by the close-camera fade copy | XenonRecomp patch 0017 makes `vmaddfp`/`vnmsubfp` round once, fixing motion-blur skinning | [0ac](archive/open-items-history.md#item-0ac) |
| 0ad | door transition rendered at the wrong ratio | wide-patch transform tolerance raised after the door camera's view row missed it (gotcha 541) | [0ad](archive/open-items-history.md#item-0ad) |
| 0ae | a light's glow appeared on the opposite side of the screen | samplers now honour fetch-constant clamp modes (gotcha 540) | [0ae](archive/open-items-history.md#item-0ae) |
| 0x | v1.0.1 needed to ship the stutter fix, subtitle language and logo skip | published in v1.0.1 | [0x](archive/open-items-history.md#item-0x) |
| 0y | Windows thread placement was a no-op | Windows affinity calls implemented; later defaults adjusted for hybrid CPUs | [0y](archive/open-items-history.md#item-0y) |
| 0b | first-visit stutter on arriving in a new area | async pipeline creation, pre-warm chain and texture-allocation fix (v1.0.1) | [0b](archive/open-items-history.md#item-0b) |
| 00n | a sign and some items were still wrong at distance | packed small textures (`cf62229`) plus the gas-station roof fix (`b37f8f7`) | [00n](archive/open-items-history.md#item-00n) |
| 4 | no mipmaps were uploaded | mip chain and packed mip tail uploaded since part 39 | [4](archive/open-items-history.md#item-4) |
| 5 | Still Creek sign had a dark smear and the GAS roundel was wrong | fixed by 00r's packed small textures and 0za #1 | [5](archive/open-items-history.md#item-5) |
| 10 | audio output and XMA decoding were missing | shipped in phase A/V (item 00e) | [10](archive/open-items-history.md#item-10) |
| 12 | keyboard-only machines could not drive player 1 | keyboard/mouse merged into pad 0 and native keyboard/mouse added (parts 91-92) | [12](archive/open-items-history.md#item-12) |
| 2(b) | XAM ordinal `0x271` was unanswered on save load | moot: saves write and load on every platform (`XamContentCreateInternal` implemented) | [2(b)](archive/open-items-history.md#item-2-b) |
| 3b | bindless heap could be exhausted | heap sized from the device limit and texture slots recycled LRU | [3b](archive/open-items-history.md#item-3b) |
| 3z | bindless heap exhausted in Still Creek | same fix as 3b: slot recycling and a device-sized heap | [3z](archive/open-items-history.md#item-3z) |
| 00c | UI / ammo counter was stale | cross-frame stream guard exact bound set to 16 KB (part 24) | [00c](archive/open-items-history.md#item-00c) |
| 00e | there was no sound | XMA decoder added and XMA buffer physical addresses translated (phase A/V) | [00e](archive/open-items-history.md#item-00e) |
| 00j | cinematics ping-ponged once a character spoke | XMA 5.1 `packet_skip` walk fixed and buffer re-arm corrected (part 29) | [00j](archive/open-items-history.md#item-00j) |
| 00k | UI text layer went stale | per-stream exactness for streams that change (`CZ_VK_GUARD_BUDGET`, part 46) | [00k](archive/open-items-history.md#item-00k) |
| 00q | zombie slicing was see-through and could show a doubled slab | user clip planes made default and triangle facing corrected; operator-verified | [00q](archive/open-items-history.md#item-00q) |
| 00r | far sign and small textures used the wrong packed mip offset | `PackedLevelOffset` handles packed small textures (`cf62229`) | [00r](archive/open-items-history.md#item-00r) |
| 0a | every frame copied first-touch streams | cross-frame stream cache built (part 22) | [0a](archive/open-items-history.md#item-0a) |
| 0 | no headless recipe skipped a cinematic | reproducible DebugJump/input recipe added to Commands | [0](archive/open-items-history.md#item-0) |
| 1 | "cinematics never end" | closed in part 29; none known to fail | [1](archive/open-items-history.md#item-1) |
| 1b(a) | debug jump was not proven usable | F2 DebugJump bridge verified by the operator (part 24) | [1b(a)](archive/open-items-history.md#item-1b-a) |
| 1b(b) | save failed on an unhandled XAM message | retracted in part 19: the save works; file-layer defects fixed (finding 52) | [1b(b)](archive/open-items-history.md#item-1b-b) |
| 1c | view-dependent whole-frame black | per-frame bump arena overflowed; arena now grows (parts 19 and 21) | [1c](archive/open-items-history.md#item-1c) |
| 1d | prologue/later cinematic split blamed on the clock | closed in phase A/V: it was the missing XMA decoder | [1d](archive/open-items-history.md#item-1d) |
| 2(a) | the prologue froze | closed in phase A/V: missing XMA decoder | [2(a)](archive/open-items-history.md#item-2-a) |
| 3 | shadow cascade was half empty and had false occlusions | address fold and 4x MSAA Y factor fixed (parts 31 and 34) | [3](archive/open-items-history.md#item-3) |
| 3d | NPC part meshes went missing | shader-cache gap closed; re-test showed parts present | [3d](archive/open-items-history.md#item-3d) |
| 0aa extra | window did not resize with resolution; "no renderer" title; Exit Game did nothing; firearms fired by themselves; first-session shader stutter | all listed as already fixed by v1.0.2 / v1.0.1 / part 108 | [0aa](archive/open-items-history.md#item-0aa) |

## Superseded, retracted or settled

| id | what was recorded | why it is no longer an action | full record |
|---|---|---|---|
| 0w | stutter remainder split into two populations | addressed by v1.0.1 async pipelines/pre-warm, part 77 texture allocation and later performance work | [0w](archive/open-items-history.md#item-0w) |
| 0s | striped-material class | root cause was the texcoord swap mask compensating twice; mask defaults to zero | [0s](archive/open-items-history.md#item-0s) |
| 0t | foliage leaf cards rendered as solid plates | alpha-to-mask is emulated as Vulkan alpha-to-coverage on MSAA EDRAM, on by default | [0t](archive/open-items-history.md#item-0t) |
| 00 | cube maps were never bound | built in part 25; cube-face fix verified in 2026-10-10; operator verdict never given | [00](archive/open-items-history.md#item-00) |
| 00l | part-47 performance plan | superseded by later plans; live to-do is `perf-plan-part122.md` §7 | [00l](archive/open-items-history.md#item-00l) |
| 00m | decal flicker | folded into the wait-for-a-sighting record (00o/00r) | [00m](archive/open-items-history.md#item-00m) |
| 00f | white patches on world surfaces | main mechanism solved in part 33; residues never re-surveyed | [00f](archive/open-items-history.md#item-00f) |
| 0ab | near actors black from screen centre rightward | targeted by the 0za #3 tile-replay fixes; not re-checked | [0ab](archive/open-items-history.md#item-0ab) |
| 3e | PP / levelling appeared broken | retracted: Case Zero needs 20,000 PP per level; progression was correct | [3e](archive/open-items-history.md#item-3e) |
| 3f | gameplay at 8-12 fps | superseded by later performance work; live to-do is `perf-plan-part122.md` §7 | [3f](archive/open-items-history.md#item-3f) |
| 7 | conservative screen-extent placeholder | never shown to matter; frame's bound moved elsewhere | [7](archive/open-items-history.md#item-7) |
| 8 | A1 boot capture exhausted as an oracle | game is completable, so boot oracle is no longer the gate | [8](archive/open-items-history.md#item-8) |
| 9 | prove still-unexercised imports | full solo and co-op playthroughs exercise the import set in practice | [9](archive/open-items-history.md#item-9) |
| 11 | VFS gap for paths without a device prefix | nothing was ever lost through it and no report traced to it | [11](archive/open-items-history.md#item-11) |
| 00b | texture cache suspected as wrong-texture mechanism | measured and retired: not the mechanism | [00b](archive/open-items-history.md#item-00b) |
| 00g | round-2 capture records | settled measurements | [00g](archive/open-items-history.md#item-00g) |
| 00h | asset extraction record | complete; remaining not-founds are the title probing | [00h](archive/open-items-history.md#item-00h) |
| 00i | flat-at-range / menu texture fault | menu and outdoor flat look solved by shader liveness fix; only a symptomless mip-overshoot signature remains | [00i](archive/open-items-history.md#item-00i) |
| 00o | part-56 operator-session record | settled record; follow-on slicing and distance defects fixed in 00q and 00r | [00o](archive/open-items-history.md#item-00o) |
| 00p | part-57 status record | settled record; follow-on slicing and distance defects fixed in 00q and 00r | [00p](archive/open-items-history.md#item-00p) |

## Recent player-facing fixes after the audit

- Issue #21: the held crowbar no longer shows other objects' textures (`final-state.md` §0,
  `instruments.md`).
- The crash a few seconds after starting, and the damaged saved shader data it could leave
  behind, are fixed (`guard-pool-claims.md`, `CHANGELOG.md`).
- Ultrawide cutscenes, the watch face and the camera in tight spaces are fixed
  (`CHANGELOG.md`, `final-state.md` §0).
- Cutscenes at 16:10 lost a tenth of their width (`CZ_VK_NO_CINE_FRAMING` in `instruments.md`).
  From Case West `4032d38`. Checked on macOS with one cutscene; not on a Steam Deck.
- Changing between two ultrawide shapes while playing (21:9 to 32:9) drew a few things with the old
  shape's projection: 3 draws after the switch, on the title screen and in play. The saved
  projections are now cleared when a resolution is applied. From Case West `710bfa1`.
- The v1.6.0 controller-sample clock regression was found before release, the tag and draft
  were retired, and the fix is on `master` (`input-latency.md`).
- Both sides of every polygon were drawn, because culling was read from the wrong register
  (gotcha 655). Found as a flicker in Case West.
- A vertex stream rewritten in back-to-back frames would have been overwritten while the GPU could
  still read it, with three frames in flight (macOS without a frame cap). Preventive: the title
  rewrites its streams every second frame, so two slots held in three crowd runs (807,000
  rewrites, none unsafe; one slot gave 229,000 unsafe of 242,000). There is now one slot per
  frame in flight (`PersistEntry::alt`). From Case West `384fc1d`. The baked ray tracing meshes
  (`Blas::bakeAddr`) still have two slots, and this was not tested there.
