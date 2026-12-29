# The guard pool's claims, and the crash as the menu loads

On 2026-12-29 a run on an M4 Pro crashed a few seconds after starting, on `cz-draw`, inside
`FlushDecodeWork`: `strlen` on the address `0xb88ca2c240013f30`. The texture decode queue was only
the victim. The fault was in the pool of worker threads it shares.

## The fault

The guard pool hashes, ahead of time, the buffers the next frame will probably draw. At each swap
`GuardPoolDispatch` waits for the last list's jobs, installs the new list, makes the result array
`out` larger if needed, and resets the counter `next`. A worker claimed a job like this:

    i = next.fetch_add(1);
    if (i >= count) break;
    run(jobs[i], out[i]);

The wait proves that no **job** is unfinished. It does not prove that no **worker** is between the
first line and the second. Such a worker holds a number from the old list, compares it with the NEW
count, passes, and writes its 40-byte result into an `out` that is about to be freed.

It needs three things at once, and they meet once per start, as the main menu's scene appears:

- the list grows, there from 16 jobs to about 2,150, so `out` (88 slots) is replaced;
- the workers are awake: the same frame gives them about 777 textures to decode;
- `next` is far past the end of `out`, because every texture sends its worker through one more
  `fetch_add`. It had reached 700 to 803, so the write lands up to 28 KB past a 3.5 KB block.

## The evidence

**The crash address is one of our hashes.** The hashes come from the game's own data, so they repeat
between runs. A trace that printed that dispatch's results had `b88ca2c240013f37` in slot 795
(`strlen` rounds an address down to 16 bytes). A result had been written over a list of string
pointers.

**AddressSanitizer names the write** in the old code, with the window widened by a sleep:
`heap-buffer-overflow`, `WRITE of size 8`, `GuardWorker`, 1,520 bytes after the 3,520-byte array that
`GuardPoolDispatch` allocated.

| M4 Pro, 240 fps cap, headless | old code | fixed |
|---|---|---|
| no added delay, 4 cores kept busy: starts with a stray write | 3 of 8 | 0 of 6 |
| window widened: starts with a stray write | 6 of 6, 2 of them died | 0 of 7 |
| widened, AddressSanitizer: starts with an error | 3 of 3 | 0 of 2 |

In the widened runs of the fixed code the stale claim still turned up, and was refused.

## It can also stop the game from starting again

One old run, with no added delay, wrote 5 results out of bounds and then looked healthy to the end.
It had written into the pipeline cache's shader text, and the cache was saved on exit. Every later
start with that file aborted at once, in the old code and the fixed one:
`newLibraryWithSource: failed assertion 'source must not be nil.'`. The file held five results in a
row, and a new cache cured it.

**Files that are already damaged** are dropped by the check in `runtime/gpu/pipeline_cache_file.h`. A
checksum alone would not have helped: the damage was done in memory, before the save, so the checksum
would have matched it. What helps is that the builds with the fault wrote no stamp. The runtime now
adds one at the end of the file, and a file without it is not used and is built again, once. The
stamp also holds a checksum, for damage on the disk. If a fault like this is found again, raise
`kVersion` in the release that fixes it.

| the saved file | before | now |
|---|---|---|
| the damaged one from that run | aborts | starts, file replaced |
| the replaced file, next start | | used |
| one bit changed | not tried | not used, file replaced |
| a stamped file, opened by an older build | starts | |

The cost on an M4 Pro, one run each, with a 23.7 MB cache: the menu appeared after 19.7 s with the file
kept and 15.3 s with it dropped, and 21.2 against 22.6 s for a program name macOS had not seen before.
The system's own store of compiled shaders was warm in all four, so a first start on another computer
can cost more. The check takes 6 ms. `pipeline_cache_file_test` makes every kind of bad file.

The list of pipelines beside it (`.keys`) has no such check. No damage was seen in one.

## The fix

The claim counter and the queued count each carry the list's number in their high half, and a claim
is a compare-and-swap. An old number fails, and `jobs`, `out` and the count are read only after a
claim is won, which is what holds the next dispatch back. The parallel command recorder had the same
fault and the same cure eight days earlier (gotcha 646); both now use `Epoch_Claimable`. The share
of hashes served ahead of time did not change (98.9% against 99.0%).

`[vk] parallel guard: refused a stale job claim`, printed once, says that a machine met the race.

## Which versions

The claim is the same in every release from v1.0.0 to v1.5.1, and in v1.6.0, which was never
published. Up to v1.1.3 the workers had no textures to decode, so the write was possible and probably
much rarer. v1.2.0 added them.

## What was ruled out

The texture queue's own counters (each job is counted once, under a lock, and `cz-draw` waits for
all of them), the hand-over of finished jobs to be freed, image creation on the workers (locked), and
the pre-zero queue (a claim there cannot pass the posted count, and each chunk has an owner).

## What misled the trace

- The first patch dropped a line and gave the pool empty lists: four clean runs that tested nothing.
  The missing "array replaced" line gave it away.
- "More jobs finished than were sent" was checked against a counter that the dispatch resets, so it
  missed the harmful case. A total that is never reset found it.
- A sleep inside the race window did little by itself. The workers had to be behind as well.
