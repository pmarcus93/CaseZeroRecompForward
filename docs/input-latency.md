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

**The number of samples is the title's clock, and v1.6.0 made it run fast.** (v1.6.0 here is commit
`56cb188`, tagged `v1.6.0` but never published; its tag and draft release were retired 2026-12-29.)
Each source (a button, a trigger, half a stick) counts how long it has been held in samples, not in
milliseconds (`sub_82803E10`). A `QUICKTIMEDRELEASE` in `padmap.txt` is a release after fewer than
20 of them (`sub_82802E20`), a held button repeats after 30, and two taps are one double tap within
15. The title takes about 100 samples a second here, so 20 are some 190 ms. The extra read added
one a frame: at a 75 fps cap a press had to be shorter than about 110 ms.

Only X (Square, the left mouse button) has such a command, `PLAYER_QUICK_TIMED_RELEASE`, and 42 items
in `items.txt` attack with it, the baseball bat and the sledgehammer among them. So a tap of X did
nothing now and then while A always jumped, which is how it was reported (2026-12-29). The live panel
had no part in it. The menus' held directions (`ACCELREPEAT`) also repeated too soon.

Now the new sample takes the place of the one before it, and is one more only when a button changed.
In a frame with nothing queued (above about 100 fps) and no change it is converted for the sticks and
the title's counters are put back after (`InputLatency_Convert`), so it is not counted. Until that was
added it was dropped: at a 240 fps cap a push of the right stick waited 4.0 ms (median of 24, worst
8.1) to be taken, against 0.0 (worst 3.2) now, with 24 of 24 quick taps in both. Predicted: the same counts as the title alone, at every
frame rate, and a newest reading as fresh as before. Taps of X of 100, 130 and 150 ms, 24 a run,
headless, how many counted as quick:

| cap | v1.6.0 (`CZ_INPUT_FRESH=2`) | now | the title alone (`=0`) |
|---|---|---|---|
| 30 | not run | 24 of 24 | not run |
| 60 | 8 of 24 | 16 of 16 (stopped early) | not run |
| 75 | 9 of 24 | 24 of 24 | 24 of 24 |
| 240 | not run | 24 of 24 | not run |

At 75 a tap of 130 ms is 22 to 24 samples in v1.6.0, 10 to 14 now and 13 to 14 in the title alone. In
gameplay with the live panel open, 24 of 24. The newest reading is still 0.00 ms old (median and
p95), against 4.7 and 9.0 without the extra read. Not tried: a person with a controller.

## 2. With a frame cap, the wait comes before the input and not after

A cap releases one frame per period. The title started its next frame as soon as it could, read
the controller, was done in about 4 ms and then stood in line, one period at each place: the
game thread behind the draw thread, the draw thread behind the frame before it, and the finished
frame at its release. At 25 fps that was some 130 ms between the read and the submit.

`runtime/host/frame_start.cpp` starts the frame later instead, by as much as it would have
queued. The one signal is how long each frame stood at its release, which the command processor
sees as the wait packet right ahead of the swap. While every frame of a window of 24 stood
there longer than a margin (8 ms, or 45% of the period), the next ones start later. A frame that
came close, or was late, gives some of it back at once. A scene that cannot hold the cap has
nothing standing there, so nothing is delayed. Without a cap it does nothing.

Five things went wrong on the way, the first three in the crowd at 75 fps:

- A fixed hold of 240 frames after a late one found the same limit again every few seconds: 17
  late frames of 6,294 against 4 without the wait. The hold now doubles each time and
  relaxes after a calm stretch.
- Frames that dipped while nothing was being delayed still raised the lead, so it never came
  back: no late frames and no gain either.
- The title's own hitches were counted as the wait's. A late frame now counts only if it had
  been made to wait for longer than it was late by, and one hitch counts once.
- **The time step became uneven**, and no count of late frames could show it. The title measures
  its step from where the wait ends, and one long sleep woke up to 5 ms late: at 30 fps the
  step spread by 2.0 ms (28.5 to 38.3) against 0.3 without the wait, with every frame still
  shown on time. The wait now sleeps in shorter and shorter parts. That was exact in one run and
  2 ms off in the whole of another, because macOS delays a thread's timers to save power, so
  the thread now asks for exact ones (`ExactTimers`).
- With exact timing the margin of 5 ms or 30% was too fine: 4 late frames in the crowd at 75 fps,
  and one at 30 fps in gameplay. Hence 8 ms or 45%.

All of the following is on an M4 Pro at 720p, headless (`CZ_NO_WINDOW=1`), with synthetic presses
and the code as it is now unless it says otherwise.

| | without (`CZ_INPUT_WAIT=0`) | on, the default |
|---|---|---|
| read to submit, 30 fps gameplay (median, 25-26 presses a run) | 112.8 ms | 38.1, 32.3, 30.8 |
| read to submit, 60 fps gameplay (18-28 presses a run) | 56.7 ms | 15.2, 14.1 |
| read to submit, 75 fps crowd (13 presses a run) | 40.7, 42.1 ms | 16.6, 15.3, 16.0 |
| late frames, 30 fps gameplay (about 800 frames a run) | 0 | 0, 0, 0 |
| late frames, 75 fps crowd (about 5,000 frames a run) | 5, 0 | 3, 0, 0 |
| spread of the time step, 30 fps gameplay | 0.26 ms | 0.37, 0.31, 0.28 |
| spread of the time step, 75 fps crowd | 0.25, 0.18 ms | 0.23, 0.24, 0.21 |

A late frame is one released over 1.25 periods after the one before. The spread is the standard
deviation, without late frames.

**Press to display** (median), windowed on a 75 Hz display, where a cap of 30 runs at 25 fps and
one of 60 at 75. Measured on earlier versions, which waited longer, and owed again: 176 to 77 ms at
25 fps, 89 to 59 ms at 75 fps.

**Not measured:** Windows, Linux and the Steam Deck, and a machine that cannot hold the cap in
the crowd (this one always could). `CZ_INPUT_WAIT=0` is the control.

## 3. The stick camera, and an artifact

**Retracted 2026-12-28: "the camera first moves three title frames after the press".** The check
read the constants of the frame's first draw, which is a shadow pass, so it timed the light's
matrix. With the frame's biggest draw instead, the camera moves in the frame that holds the press, in
32 of 32 checks at 30 and 60 fps.

What there is instead is the title's own smoothing (`sub_8246F9A8`). Each frame turns the picture
20% of the way to where the stick has aimed it, whatever the frame's length, so in a steady turn
it trails by four frames. The mouse camera stays only 10% behind and hardly trails.

QUICK CAMERA (`quick_camera`, off by default, because it changes how the original feels) makes a
frame longer than 1/60 s cover what the 60 fps frames in it would have. It never slows the camera:
a shorter frame keeps the title's own step. Measured trail in a steady turn:

| | off | on |
|---|---|---|
| 30 fps | 133 ms | 59 ms |
| 60 fps | 67 ms | 67 ms |

30 fps comes out below 60 because the picture is judged right after its step, and a longer step
covers more at once. `CZ_QUICK_CAMERA=0/1` wins over the setting.
