# The title's wait for an idle renderer

Status (2026-12-26): works in automated runs on macOS at 30 fps and in one play session (30, then
60 fps); on by default since 2026-12-26, `CZ_IDLE_DRAIN=0` is the control. It acts only while
frames are given an exact time on screen (last section). Owed: Windows.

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

## The menu flicker (2026-12-26, fixed)

The first person to try the switch saw the zombies behind the main menu flicker: whole, missing,
or only heads, arms and feet. Every recording with the switch on updated the menu's level twice
a frame (7 of 7), and none with it off did (0 of 13).

The title keeps 18 update lists, each with its own clock (`sub_82497280`), and the menu's level is
in 17 of them. A member is updated whenever a list's clock is past the one it was last updated to.
Five of the lists are held for a moment while the menu opens and stay behind by that much. Held
for more than a frame (50 ms with the switch off) they never catch the level and do nothing. Held
for less (16.5 ms with it on) they do: the level is updated for them, then again for the rest,
every frame from then on. The steps add up to the right time, but the picture breaks.

So this is the title's own fault, waiting for a short enough hold. The original project recorded
the same symptom, "zombie flicker from showing to not showing but only in main menu"
(phase5-notes.md), and never explained it. This may be the cause; it was not tested there.

`cpu/update_once.cpp` hides a list that is behind another one holding the same level, so one
update is left, with the whole step. It is on whether or not `CZ_IDLE_DRAIN` is;
`CZ_LEVEL_UPDATE_ONCE=0` is the control. Same build, switch on, at the menu:

| | updates a frame | pictures (12 a side) |
|---|---|---|
| kept to one | 1 in all 238 | every zombie whole |
| control | 2 in 218 of 220 | zombies missing or in pieces in several |

Why two updates break the picture was not traced.

## Played (2026-12-26, M4 Pro)

About 2.5 minutes of play, the last 50 s at 60 fps. The player saw nothing wrong. 49 renderer
waits of 3 ms or more in the whole session, median 8.1 ms, longest 27.9 (66 ms each before). The
level was updated once in every frame.

In play, 5 frames that came right after such a wait took 65 to 96 ms, in `WaitForDraw` (steps
33 33 35 65 34), all at 30 fps. Three more frames over 45 ms had other causes: the audio thread
(147 ms), the update itself (146 ms), and the frame after the first of those (51 ms).

**RETRACTED the same day: "part of the delay moves to the next frame".** It was there before the
switch. When the pause menu opens or closes, the title draws two frames in one step, one of them very
light (48 draws). Each has its own 33 ms on screen, so a later step waits for the extra one, in
its `Swap` (`sub_82841F00`) or in `WaitForDraw`. Pause menu opened and closed three times by script,
30 fps, 720p, one run a side, 9 waits in each:

| | off | on |
|---|---|---|
| the wait | 64 to 66 ms | 5 to 13 ms |
| the title's steps, typical | 33 71 35 11 55 27 34 | 33 35 42 29 36 58 34 |
| longest step around a wait, median / worst | 71 / 76 ms | 60 / 66 ms |
| longest time a frame was shown, worst | 67 ms | 33 ms |

What the switch removes is the wait. The extra frame's step stays, and on screen every frame
around the 9 waits was shown for 33 ms. Removing that step too would mean not showing the extra
frame; not tried. The hitch log's `R` lines (long waits for the ring to reach a fence, with the
fence numbers) are what showed the second swap.

## Where it acts, and the late-frame rule (review, 2026-12-26)

A frame released early needs something to space it on screen. The renderer says at each present
whether it asked for an absolute display time (`Vd_FramesSpaced`), and queued frames are released
early only while it does. So the wait keeps its full length with VSync off, with the cap off, and
on a display that takes only relative times (NVIDIA's Windows driver on an Optimus laptop panel),
where nobody has tried it. The log says which: `[vd] a wait for the renderer ...`. With VSync off
on the Mac the waits are back at 64 to 66 ms.

`CZ_CAP_LATE`, on by default on Windows and iPadOS and off on macOS, releases a late frame early.
It timed a frame from the last release, and a release brought forward made the next frames look
late, so it took back the borrowed time. A release now counts from when its vblank was due.
Pause menu route on the Mac with `CZ_CAP_LATE=1`, 9 waits, one run each, refreshes (120 Hz) each of
the last 900 frames was held:

| | 2 | 4 (even) | 6 |
|---|---|---|---|
| before | 43 | 843 | 13 |
| after | 14 | 871 | 14 |
| `CZ_IDLE_DRAIN=0` | 2 | 895 | 2 |
| after, `CZ_CAP_LATE=0` (the Mac's default) | 3 | 893 | 3 |

The pairs left (17 then 50 ms) are not in the targets, which are 4 refreshes apart in 896 of 899.
In that run most frames were handed over 18 to 22 ms before their target and shown 26 ms after it,
two refreshes later than frames handed over earlier. A frame released early is one of those, so it
comes out on time between late ones. Not fixed: it needs a longer lead in the present pacing.
