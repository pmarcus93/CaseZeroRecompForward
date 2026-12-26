# The title's wait for an idle renderer

Status (2026-12-26): in progress on macOS, `CZ_IDLE_DRAIN=1` turns it on, OFF by default. It
removes the wait and does not yet keep the screen even, so it is not a fix.

## The problem

Before it frees or replaces something the renderer may still use, the title calls
`Render_WaitUntilIdle` (`sub_827C4DF8`). It signals its Draw Thread (`sub_827D3898`), which
inserts a fence and blocks until the ring has reached it (`sub_82846068`, `sub_82845230`).
Callers seen in play: a cinematic starting, a level change, a character model released, worn
clothes arriving, dialogs and menus (`docs/symbol-map.md`).

The ring is not only drawing. Each queued frame ends in a wait that the swap-queue walker
releases, and that walker runs in the vblank interrupt, two vblanks a frame. The title runs up
to two frames ahead, so the fence is reached two whole cap periods later: 66.5 ms at 30 fps,
measured in 19 of 21 late game frames of one play session and 12 of 13 of the next.

## What the switch does

While that call runs, a queued frame gets its vblank at once (`gpu/vd.cpp`). The fence is still
reached only after all the drawing before it, so what the title is protected from is unchanged.

## Measured (M4 Pro, crowd route, 30 fps, 720p, one run a side, the machine not quite idle)

| | off | on |
|---|---|---|
| waits of 3 ms or more | 20 | 10 |
| their total | 1,131 ms | 63 ms |
| the median | 66.0 ms | 5.6 ms |
| frames near a wait that left the screen after under 25 ms | 2 of 111 | 41 of 69 |

The waits on this route are all in loading and menus, none in play.

**The last row is the open problem.** The prediction was that present pacing would hold the
frames released early for their full time. It does not: they pass within a few milliseconds,
so two frames of movement are skipped instead of the title standing still for two. Some of the
times read are below one refresh of the 120 Hz screen (8.3 ms), so they cannot all be real
flips, and the display times need a second source before the next conclusion.

Next: make the pacer keep a released frame's place in the cadence, then repeat with several
runs a side, then a picture check, then play.
