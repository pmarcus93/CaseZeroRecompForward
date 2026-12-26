# Waiting for the audio thread

Status (2026-12-26): works in automated, muted runs on macOS. On by default on
every platform since 2026-12-26, `CZ_AUDIO_ASK_FAST=0` is the control. Owed: a play session with sound (nobody has listened to it yet), Windows.

## The problem

The title's main thread sometimes asks its audio thread a question and stands still until the
answer comes (`sub_82753D00`, which polls once a millisecond). The audio thread (`sub_82761740`)
reads its messages at the start of a tick, updates, and sleeps until 10 ms have passed. Its work
takes well under a millisecond, so nearly all of the wait is that sleep. Questions asked one after
another each wait for a tick of their own.

Seen in play: 13 questions in a row from `sub_8245D510`, called from the dynamic prop code, about
10 ms each (128 to 135 ms in one frame, three sessions), and about 317 ms of them in the frame
that leaves a game for the main menu.

## What the switch does

A turn of the wait calls `sub_82710568`, which has no other caller, and ends in a 1 ms sleep.
Only that sleep and the one that ends the audio thread's tick are touched, known by their
caller's stack frame: the audio update can also sleep, for a free parameter, and messages must not
be read in the middle of it.
That sleep now wakes the audio thread, which reads its messages with the call its next tick would
have begun with (`sub_82753B68`), on its own thread and at a point where it was only sleeping. It
then sleeps out the rest of the tick, so its updates stay 10 ms apart. The asking thread goes on
as soon as the messages have been read (`cpu/audio_ask.cpp`).

## Measured (M4 Pro, boot to play, 30 fps, 720p, sound muted)

One run a side with the same build, about 765 questions in each:

| | off | on |
|---|---|---|
| all the waiting, whole run | 52 ms | 1 ms |
| waits of 3 ms or more | 5 | 0 |
| worst frame's share | 24 ms | 0.4 ms |

Two more runs with the previous build, without the switch: 41 and 46 ms. This route does not reach
the questions in a row; the next one does.

### Quitting to the main menu

A scripted route jumps into play, walks, and quits from the pause menu. That asks the questions
in a row through the same calls as the long frame in play (`sub_8245D510` from `sub_822FC2D8`).
Two runs a side, same build, in the frame that quits:

| | off | on |
|---|---|---|
| waiting for the audio thread | 167, 155 ms | 0.8, 0.8 ms |
| waiting for the renderer | 91, 96 ms | 245, 145 ms |
| the whole frame | 285, 278 ms | 272, 172 ms |

So the audio wait goes, but this frame gets little shorter: the time comes back as renderer
waits, with `CZ_IDLE_DRAIN=1` on in all four runs. The frame makes 23 of those waits, the first
about 8 ms and the later ones about 33 ms, one frame period each. The likely reason, read from the
code and not tested, is the limit on borrowed time in `gpu/vd.cpp` (6 vblanks, about 100 ms), which
the first few use up. Left alone, because a loading screen follows.

The long frame in play is not like that. In the session recorded with `CZ_IDLE_DRAIN=1` it was
147 ms, 128 of them for the audio thread and 8 for the renderer, so about 20 ms should be left.
That is a prediction: no scripted route reaches that frame.

### The sound

`CZ_AUDIO_DUMP=file` records what the title mixed. The four recordings of the quit route (61.6 s
each) have no invalid samples, no clicks and no dropouts, and the same three silences (boot and
the two loading screens) to within half a second. Loudness per 50 ms correlates at 0.984 to 0.989
between on and off, against 0.988 for the two runs with it on and 0.992 for the two with it off.
This finds missing, late or cut-off sound in what the route plays; it does not replace listening.

## The other long frame: zombies spawned when a level starts

Every session also has frames with 80 to 130 ms of computing in the update, just after a level
starts and again some seconds later. A profile of the first one puts about nine tenths of the
main thread's time there under one call: a broadcast event (`sub_8247ECB0`) that reaches code in
`missionspawnzombie.cpp` and `zombiewarehouse.cpp` and builds zombies one after another. The later
one was not profiled; it has the same 229 or so audio questions in it. See `zombie-fill.md`.
