# Shorter input delay

What the port changes about when the title reads the controller, why, and what each change was
measured to do. The instrument is `input-delay-timer.md`; the pacing side (how long a finished
frame waits for the display) is `present-pacing.md`.

The code is `runtime/cpu/input_latency.cpp`, whose guest addresses are Case Zero's.

## 1. The controller is read as the game uses it

The title polls the controller on a thread of its own, about every 8 ms, into a queue, and takes
the queue over once a frame. So the newest input of a frame was as old as the last poll.
`InputLatency_BeforeTake` makes the title poll once more right before it takes the queue. The
earlier samples stay in it, so a short press between two frames is still seen.

Predicted: from about 4 ms old (8 at worst) to under 1. Measured on a menu at the 30 fps cap,
age of the newest reading when the title took its input, every frame:

| | median | p95 | worst |
|---|---|---|---|
| `CZ_INPUT_FRESH=0` (554 frames) | 4.90 ms | 9.31 | 9.91 |
| on, the default (581 frames) | 0.00 ms | 0.00 | 0.26 |

## 2. With a frame cap, the wait comes before the input and not after

A cap releases one frame per period. The title started its next frame as soon as it could, read
the controller, was done in about 4 ms and then stood in line, one period at each place: the
game thread behind the draw thread, the draw thread behind the frame before it, and the finished
frame at its release. At 25 fps that was some 130 ms between the read and the submit.

`runtime/host/frame_start.cpp` starts the frame later instead, by as much as it would have
queued. The one signal is how long each frame stood at its release, which the command processor
sees as the wait packet right ahead of the swap. While every frame of a window of 24 stood
there longer than a margin (5 ms, or 30% of the period), the next ones start later. A frame that
came close, or was late, gives some of it back at once. A scene that cannot hold the cap has
nothing standing there, so nothing is delayed. Without a cap it does nothing.

Three things went wrong on the way, all in the crowd at 75 fps:

- A fixed hold of 240 frames after a late one found the same limit again every few seconds: 17
  late frames of 6,294 against 4 without the wait. The hold now doubles each time and
  relaxes after a calm stretch.
- Frames that dipped while nothing was being delayed still raised the lead, so it never came
  back: no late frames and no gain either.
- The title's own hitches were counted as the wait's. A late frame now counts only if it had
  been made to wait for longer than it was late by, and one hitch counts once.

**Read to submit** (median, ms), M4 Pro, 720p, headless (`CZ_NO_WINDOW=1`), synthetic presses:

| | `CZ_INPUT_WAIT=0` | on, the default |
|---|---|---|
| gameplay, 30 fps | 112.9 (29 presses) | 34.1 (28) |
| gameplay, 60 fps | 56.7 (28) | 16.2 (28) |
| crowd route, 75 fps | 39.9 (13) | 15.8 and 14.1 (13 each) |

**Press to display** (median), windowed on a 75 Hz display, where a cap of 30 runs at 25 fps and
one of 60 at 75. Measured on versions before the last two corrections above, and owed again:
176 to 77 ms at 25 fps, 89 to 59 ms at 75 fps.

**Late frames** (over 1.25 periods, release to release). Headless crowd at 75 fps, about 5,300
frames a run: 5, 3 and 1 with the wait, 10 and 0 without; the title's own hitches make that
spread. The same route windowed with the final code: 0 of 6,271. Gameplay at 30 and 60 fps: none
in either arm. Crowd at 37.5 fps, an earlier version: none in either arm.

**Not measured:** Windows, Linux and the Steam Deck, and a machine that cannot hold the cap in
the crowd (this one always could). `CZ_INPUT_WAIT=0` is the control.
