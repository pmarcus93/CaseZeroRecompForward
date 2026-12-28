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
