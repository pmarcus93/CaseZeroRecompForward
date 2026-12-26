# The title's wait for an idle renderer

Status (2026-12-26): works in automated runs on macOS at 30 fps; `CZ_IDLE_DRAIN=1` turns it on,
OFF by default until it has been played. Owed: a play session, 60 fps, the frame cap off, Windows.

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

1. **Release.** While that call runs, a queued frame gets its vblank at once (`gpu/vd.cpp`). The
   fence is still reached only after all the drawing before it, so what the title is protected
   from is unchanged.
2. **Pay back.** A vblank brought forward does not move the later ones, so the next frame is
   released when it would have been. The display pacer is told how far ahead the released frames
   are (`Vd_BorrowedNs`) and keeps their places; without that it took them for a schedule that had
   drifted and showed them at once.
3. **Step.** With its queue empty the title would run its next frames in a burst and then stand
   still, which only moves the jump to a later frame (17, 1, then 82 ms). In play, the next frames
   are held a cap period apart (`Vd_StepAfterIdle`).

## Measured (M4 Pro, crowd route, 30 fps, 720p)

The route has no such wait in play, so `CZ_IDLE_INJECT=61` asks for the title's own wait every 61
game frames. One run a side, 22 waits in each:

| in play | off | on |
|---|---|---|
| the wait, median / longest | 66.5 / 66.8 ms | 10.7 / 22.6 ms |
| the title's steps around one | 33 72 4 25 33 | 33 36 41 24 33 |
| longest step | 72 ms | 43 ms |
| steps under 25 ms | 46 | 16 |
| frames shown for over 45 ms | 1 | 1 |

Without the injected waits, before step 3 was added (two runs a side): waits of 3 ms or more went
from 20 and 20 to 12 and 9, their total from 1,172 and 1,204 ms to 113 and 92, and 95 to 97% of
frames were shown for 33 ms on both sides.

**The display times come from `CZ_VK_PACE_TRACE`** (`VK_GOOGLE_display_timing`). The hitch
recorder's `D` lines come from `vkWaitForPresentKHR`, which on MoltenVK returns up to about 80 ms
before the frame is shown when it was presented early. An earlier version of this page read them
and said the released frames passed too fast. They did not in the runs traced since.
