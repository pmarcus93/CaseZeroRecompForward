# Waiting for the audio thread

Status (2026-12-26): works in automated, muted runs on macOS. `CZ_AUDIO_ASK_FAST=1` turns it on,
OFF by default. Owed: a play session with sound, Windows.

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
the 13 questions in a row, so what it does for them is still to be seen in play.

## The other long frame: zombies spawned when a level starts

Every session also has frames with 80 to 130 ms of computing in the update, just after a level
starts and again some seconds later. A profile of the first one puts about nine tenths of the
main thread's time there under one call: a broadcast event (`sub_8247ECB0`) that reaches code in
`missionspawnzombie.cpp` and `zombiewarehouse.cpp` and builds zombies one after another. The later
one was not profiled; it has the same 229 or so audio questions in it. Nothing was changed.
