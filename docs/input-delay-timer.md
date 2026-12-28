# The input delay timer

How long a controller press takes to reach the display, and in which part of the port it
waits. For development: off unless `CZ_INPUT_TIMER=1` (or the live panel) turns it on.

It exists because a player's "everything reacts late" is not a number, and the usual suspects
(queued frames, VSync, the controller's connection) sit in different places and need different
fixes.

## The four points, on one clock

| | point | where |
|---|---|---|
| a | the host sees the press | `runtime/host/window.cpp`, the controller read |
| b | the game reads it | `runtime/kernel/imports.cpp`, `XamInputGetState` |
| c | the frame made from it is submitted | `runtime/gpu/vk_renderer.cpp`, after `SubmitFrame` |
| d | that frame reaches the display | present feedback, where the driver gives it |

Every time is `steady_clock`. The panel and the log show a to b, b to c, c to d and the total,
each as last, median and worst. A step that could not be measured is **N/A**, never an estimate.

## How a press is tied to its frame

Nothing is matched by time. Each hop is carried by a number the data already has, or by one
that travels inside the data:

1. **a to b: the XInput packet number.** The host raises it when the pad changes; the press is
   read when the title is given that packet or a later one with the button still down.
2. **b to the title's frame: its own input queue.** The title polls more often than it draws
   and queues the samples (up to 32). Once a frame it takes the queue over. The timer hooks
   that function and looks for the packet number among what was taken.
3. **The frame's number: the title's own counter**, read as the game thread hands the frame to
   the draw thread, and again as the draw thread begins it.
4. **To the renderer: inside the frame.** `VdSwap` writes the number as a fifth body word of the
   `XE_SWAP` packet, so it passes the ring, the pump and the pump split's log with the frame's
   own commands. With the timer off the packet is the four-word one.
5. **To the display: the present id** the display feedback names.

The three guest functions are the only Case Zero addresses, all in
`runtime/cpu/input_timer_guest.cpp`. Another port of the engine replaces that file and takes
`runtime/host/input_timer.*` as it is.

b to c is also split in the log, because that is where a frame has the most places to wait:
`taken` (the title's queue), `frame` (the rest of its update), `draw starts` (the wait for the
draw thread), `swap written` (drawing) and `submitted` (the pump and the renderer).

## The camera check

After a push of the right stick the timer also says which submitted frame is the first where the
camera moved, from the constants of the frame's first draw. It shares nothing with the
numbers above, so it checks them: a camera moving BEFORE the tagged frame would mean the tag is
wrong. It is judged only when the camera had been still, and only in the log.

It also shows what the four steps leave out: **c is the frame that contains the input, not the
frame where the game shows a reaction.** See the results below.

## What it cannot see

- Anything before a: the controller, Bluetooth or USB, the system's controller driver. `host
  looked N ms before` is how old the press may already have been from our own polling.
- Anything after d: the monitor's processing and its panel.
- Input the title never reads. A press let go between two reads is reported apart, as lost.
- **Display times on macOS when the window is not shown.** MoltenVK reports a time even when
  Metal gave it none: the moment its own callback ran, next to our present call. Such a value
  looks plausible and is wrong, so a time within 200 us of a present call is refused, counted
  and shown as N/A. `VK_KHR_present_wait` is not used for d there either (`present-pacing.md`).
- Keyboard and mouse input that the native path hands to the title itself.

## Switches

```
CZ_INPUT_TIMER=1                          on; one line a press, a summary every ten
CZ_INPUT_TIMER_TEST=read:MS,submit:MS,show:MS   the proof: a delay added inside one step
CZ_INPUT_TIMER_PRESS=INPUT[:START_S[:EVERY_MS]] press one input again and again, at the host
```
`CZ_FAKE_PRESS_SEQ` feeds the game at b, so its presses have no step a and are marked
`synthetic`. `CZ_INPUT_TIMER_PRESS` presses at a, takes over from that sequence at `START_S`,
and varies its interval so that it does not press at the same point of every frame. `NONE`
presses nothing: at `START_S` it gives the game back to the real controller.

## The proof (2026-12-28, M4 Pro, 75 Hz display, a 30 fps cap that runs at 25)

A delay of 100 ms added in one step must raise that step by about 100 ms and no other.
Medians, ms, on a menu:

| run | a to b | b to c | c to d | total |
|---|---|---|---|---|
| nothing added | 4.8 | 137.4 | 29.8 | 171.5 |
| `read:100` | **106.2** | 132.0 | 34.9 | 272.1 |
| `submit:100` | 4.7 | **238.9** | 38.5 | 284.5 |
| `show:100` | 6.0 | 151.2 | **135.0** | 292.7 |

`show` also raises b to c by 14 ms: it holds the renderer's thread, and the frame behind it waits.

## What it has shown so far (scripted presses, in gameplay)

- **No delay near 1 second.** The complaint this was built for came from the sister port, and
  real controller presses are still owed here.
- **The camera first moves three title frames after the frame that holds the press.** 41 of 41
  checks, at 25 and at 75 to 115 fps, with 2 and with 3 frames in flight. So it is counted in
  frames, not time, and it is decided before the renderer. Whether the original game does the
  same on hardware is not known.
- **The delay therefore follows the frame rate.** From the press to the submit of the first frame
  with a moved camera, medians: 260 ms at 25 fps, 83 ms at 75 fps.
- **2 frames in flight instead of 3 changed nothing up to c** at the 30 fps cap. Its effect on d
  is not measured.
- **With no cap, frames wait for the display**: c to d was about 67 ms at 75 fps against 30 to 40
  at the cap. Seven presses in one run, so a lead and not a result.
