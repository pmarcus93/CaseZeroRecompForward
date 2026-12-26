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
| `manual` | 17 | read by hand, in `config/symbols_manual.tsv` |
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

Found by following direct calls down from the update and the render to every wait, sleep and
allocation, then reading what was there. These are candidates for a hitch, not causes: no
gameplay recording has blamed any of them yet. Calls through a pointer (virtual functions,
callbacks) were not followed, so the list is not complete.

| suspect | what it does | why it could hitch |
|---|---|---|
| `Streaming_FinishLoadedAssets` (`sub_8226FF00`) | each frame, finishes assets that streamed in, for up to 2 ms (the float at `0x829DD3B4`, read nowhere else by a direct access) | the clock is checked only AFTER each asset, so one expensive asset overruns the budget by all of its own cost |
| `Render_WaitUntilIdle` (`sub_827C4DF8`) | stops until the Draw Thread has finished everything | costs up to a frame or more each time. 74 call sites; clothing, cinematics and screen changes are among them, and so is the per-frame render when either of two settings has changed |
| `Audio_AllocMessage` (`sub_8270FFD0`) | sleeps 1 ms and retries, up to 32 times, when the audio message pool is empty | up to 32 ms at best, longer where the system rounds a 1 ms sleep up |
| `File_PollUntilDone` (`sub_8276D588`) | polls a file operation until it is done | the caller waits as long as the disk takes |

Checked and set aside: the two 3 ms sleeps in the zone loader (`sub_8226DB60`). The one at
`0x8226E668` is on the path taken when a file fails to open; the other was not read closely.

What a recording should show if one of these is guilty: `Create Streamed Asset(ms)` well
over 2 ms for the first, and for the others a long wait on the Main Thread, inside whichever
scope made the call.
