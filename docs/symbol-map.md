# The symbol map, and the profiler the game shipped with

**What this is.** `tools/symbol_map.py` reads your copy of the game and writes
`config/symbols.tsv`, which says what the title's own functions are: a name, a source file,
or both, with the evidence.
It is the first step of a *partial* decompilation: map the parts we need to understand,
then patch them with hooks. Matching source for all 57,806 functions is not a goal, because
the recompiled code already runs.

## What may be committed

Nothing taken from the game. The rule for this work:

- **Never committed:** decompiled or disassembled code, assets, and bulk extracts of the
  image, `config/symbols.tsv` included. They are generated from your own copy of the game
  and gitignored, like `ppc/`. Decompiler projects and exports go in `decomp/`, also ignored.
- **Committed:** our tools, our hooks, the names we chose (`config/symbols_manual.tsv`), and
  findings described in our own words, citing only the few names a finding needs.

This is not a clean-room process in the strict sense, where one team studies the original
and another, which never sees it, writes the code. Here the same people do both.

## Using it

```
grep -i zombie config/symbols.tsv
python3 tools/symbol_map.py            # regenerate, after ppc/ or symbols_manual.tsv changes
python3 tools/symbol_map.py --check    # exit 1 if your generated file is stale
```

`assets/` and `ppc/` are gitignored, so from a second worktree pass `--game <main checkout>`.

## What it holds (2026-12-26)

| level | functions | what it is worth |
|---|---|---|
| `manual` | 23 | read by hand, in `config/symbols_manual.tsv` |
| `scope` | 47 | times itself under that name; the label may belong to an inlined callee |
| `log` | 85 | names itself in a debug string; now and then the string names an object instead (`824289F0`) |
| `vtable` | 2,036 | the class is a fact, `vfN` is only a slot; nearly all Havok |
| `label` | 12 | submits a counter that names no single method |
| `file` | 1,029 | no name, but an assert gives the source file |
| `near` | 3,794 | source file inferred from the neighbours |

That is about 2,180 named functions and 4,840 placed ones. **The other 50,800 are unknown**, so a
function's absence says nothing about it.

`near` is a guess with a measured error rate. Hide each function whose file is known,
predict it from the known functions on either side, and the prediction is right 240 times
of 247. The linker mostly kept each source file's functions together. That test can only
cover functions that carry an assert, so treat 97% as the rate for those, not for all.

## The engine's profiler still runs

The frame profiler was compiled into the retail build. Its functions, under the names we
gave them:

| function | role |
|---|---|
| `Time_Now` (`sub_82787A78`) | read the clock; called at the start and end of a timed scope |
| `Time_ElapsedSeconds` (`sub_82787AA0`) | turn two clock readings into seconds |
| `Profiler_GetGroup` (`sub_8276B880`) | find a group by name; first pass through a scope only |
| `Profiler_GetCounter` (`sub_8276B638`) | find or create a counter by name; first pass only |
| `Profiler_Submit` (`sub_8276B5F8`) | record a counter's value, in milliseconds for a timing |

`Profiler_Submit` has no "is it enabled" test: every call adds the value
to the counter's entry for the current frame. 75 functions call it, for a frame total
(`Frame`, `Update`, `Render`, `Draw`, `WaitForDraw`, `GPU`) and for each manager below that.

Layout, read from the three functions:

| where | what |
|---|---|
| `0x82A8A270` +0, +4, +8 | counter array, capacity, count |
| +12 | history length in frames |
| +20, +24, +28 | group capacity, count, array |
| counter (84 bytes) +0 | name, at most 64 characters |
| counter +64, +68 | history (floats), group |
| group (68 bytes) +64 | the current frame number |

**Why it matters.** Our own instruments time our threads. They can say the title's main
thread was late, not what it was doing. One hook on `Profiler_Submit` would give the
title's own answer for every frame, including the one that hitched. That hook is not
built.

Three cautions for whoever builds it:
- **Scopes nest.** `Update` contains `cAIManager::Update`, so the values do not sum to the frame.
- **Some counters are counts**, not times: their names end in `(num)` or in nothing.
- **A wait inside a scope is charged to that scope.** A slow scope may have been blocked or
  descheduled rather than busy, so pair it with thread CPU time.

## What can hold up the Main Thread (read 2026-12-26, none of it measured)

Found by following calls down from the update and the render, then reading what was there.
These are candidates for a hitch, not causes: no gameplay recording has blamed any of them
yet. Calls through a pointer were followed only in places, so the list is not complete.
"Checked" means the calls were confirmed in the image; the rest is one reading.

| # | suspect | what it does | why it could hitch |
|---|---|---|---|
| 1 | load callbacks, `sub_8248F728` (checked) | early in each update, runs EVERY finished-load callback from two queues | no time limit, and the second queue's lock is held throughout. A zone's collision data (up to 1.9 MB) is set up here. The title does not time it by itself, so it shows only as `Update(ms)` |
| 2 | finishing streamed assets, `sub_8226FF00` (checked) | up to 2 ms a frame (the float at `0x829DD3B4`) | the clock is checked only after each asset, so one asset overruns by all of its own cost. See the table below |
| 3 | releasing a streamed character model, `sub_825A9628` (checked) | destroys the model's copies, and `Render_WaitUntilIdle` runs for them | the main thread stands still until the Draw Thread has finished, possibly several times in a row. Can also happen inside 2 |
| 4 | asking the audio thread, `sub_82753D00` | sends a question and sleeps in 1 ms steps until the answer comes | most callers set no time limit. Used around cinematics |
| 5 | clothing change, `sub_82226920` (checked) | one `Render_WaitUntilIdle` for each part replaced | appears to be the players' own outfits only |
| 6 | waiting for a file, `sub_8276D588` | polls until a read is done, yielding between tries | no ordinary gameplay path to it was proven; first use of a prop and the end of a cutscene are possible ones |

`Render_WaitUntilIdle` (`sub_827C4DF8`) has 74 call sites, and most belong to loading, menus,
movies and cinematics. The two in the per-frame render sit behind settings that seem never
to change in play.

**What one streamed asset costs (suspect 2).** The type is the top four bits of the word at
item +4.

| type | work on the Main Thread | could it be spread over frames? |
|---|---|---|
| 3, world object | creates models and textures, then builds the object; up to 17 additional files in one item | between files, the best candidate. The item's shared buffer and its queue entry must be kept alive, and a zone unload must be able to cancel it |
| 8, object textures | creates and copies each texture; the largest set is 61 textures, 3.4 MB | per texture looks possible. An entry must never be done twice, because creating a texture edits its header in place |
| 9, common textures | up to 17 textures, 2.2 MB | harder: the set can be found by name before it is full |
| 10, colour texture | one texture | nothing to split |
| 6, clothing | see suspect 5 | the wait protects memory the Draw Thread may be using, so it cannot simply be removed |

**Checked and set aside.**
- *Unpacking.* The asset path contains the decompressor, but a background thread unpacks
  first and the main thread is handed the result.
- *`Audio_AllocMessage`* (named so here for a few hours): `sub_8270FFD0` allocates a named
  PARAMETER of a message, not a message. It sleeps only when all 5,120 are in use.
- *Our own file layer.* Reads hold a lock per file and no global one.

**How to settle it.** `CZ_HITCH_LOG` (`docs/instruments.md`) times suspects 1, 2 (by type), 4
and 6 and every renderer wait next to the title's own scopes; `tools/hitch_report.py` ranks
what the late frames spent their extra time on.

**First recording (2026-12-26, M4 Pro, the crowd route, 30 fps, 720p).** It stays in one
place, so it says little about streaming while exploring. In 1,357 settled frames the game
itself was never late. The worst single frame of each suspect: world objects 3.8 ms (so the
2 ms limit is overrun, as read), object textures 0.6 ms, load callbacks 0.08 ms, audio waits
under 0.1 ms. No file wait and no renderer wait was seen in play.

The one late frame on screen was not the game's: when the world first appears, one frame
uploads about 705 textures (41 MB), with 33 to 50 ms booked to decoding them. It happened in
three runs of three, and the frame stayed up 56 to 59 ms in the two that were recorded.

**First play session (2026-12-26, same machine, 30 fps, 76 s of settled play).** 21 late game
frames, and 19 of them were `Render_WaitUntilIdle`: the wait nearly always took about 66.5 ms,
two frames at 30 fps. That fits the title running two frames ahead of the screen and the wait
lasting until both have been shown, rather than the renderer having 66 ms of work; the
mechanism is not confirmed. The other two were one wait for the audio thread (129 ms, with
106 ms of renderer waits in the same frame) and one frame of 110 ms of computing in the
update, not yet named. So suspect 3, or its relatives, is the first one play has blamed.

Not every one of them was seen: 5 frames stayed on screen too long, 3 of them the game's, 1
behind the renderer and 1 after the game. A late game frame can still show as a jump in
movement when no frame was late on screen.

**RETRACTED the same day: "a slowdown, cause unknown".** In the third session the game ran at 0.15
to 0.6 s a frame for about 27 s, all of it inside `cLevel::Render`, and this section said no debug
option had been switched on. One had: the log shows F4's `ENABLE COLLISION VIEWER` going ON and
OFF around that stretch, and the cost starts and stops between one frame and the next with the
same scene on screen (33 ms, then 624; 474, then 33). It was missed because the search for
`[debug]` lines dropped every line holding a `0x82A5....` address, to hide the start-up list. The
viewer is a debug drawing aid, so this says nothing about the game in play. Not reproduced on
purpose.
