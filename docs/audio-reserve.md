# The sound kept in reserve, and the dropouts in the log

Status (2027-01-01): on by default on every platform. Checked by a simulation and in muted runs on
Windows. Owed: a play session with sound, a macOS and a Linux build, and a log from a PC that is short
of memory.

## The report

A Windows player had trouble with the sound and a little lag. Their log had 8.5 minutes of play:

| | their PC | our laptop |
|---|---|---|
| system memory free | 0.7 to 1.2 GB | 4 to 6 GB |
| memory the game asked for | 6.5 to 7.2 GB | 5.7 to 6.8 GB |
| of it, in RAM | 1.0 to 1.5 GB | 2.4 to 3.1 GB |
| driver frames a second | about 180 (one count, over 18 minutes, loading included) | 187.5 |

The frame rate held 58.5 to 59.9 under a cap of 60. So the likely cause is short stalls while Windows
brings memory back. That is not proven: the log had nothing about the sound running out.

## Why a short stall was heard

The pump asks the title for 256 samples every 5.333 ms by the clock. Time lost to a stall is never made up,
on purpose: a burst of late frames is something the title never produced. But nothing was kept ready
either, so the queue was often empty when the device, which takes 2048 samples at once, came for more.

## What it does now

`Audio_FrameWaitUs` (`runtime/audio/audio_reserve.h`) sets the wait from what is queued:

| queued | the pump asks |
|---|---|
| under the reserve (100 ms) | twice as often, until the reserve is there again |
| up to 53 ms above it | by the clock |
| more | an eighth less often |

The last row is for clocks that differ. Ours is slightly fast (5333 us), so over about an hour the queue
used to fill to its 200 ms limit, where frames are thrown away. The simulation found it.

**The price** is that sound comes about 100 ms later than before. `CZ_AUDIO_RESERVE_MS` sets it, 0 to 140;
0 is the old behaviour and the control.

**Cinematics** follow the sound the title has mixed, not the sound that was heard, and the title does not
know about the reserve. So voices come that much later against the picture there too. Nobody has judged the lip
sync yet: compare a scene with dialogue against `CZ_AUDIO_RESERVE_MS=0`.

## The line in the log

SDL's own queue plays silence when it is empty and tells nobody. `runtime/audio/audio_ring.h` replaces it
and counts. At most every 10 s, and only when sound went missing:

```
[audio] 5 dropouts, 123 ms of sound missing in the last 10 s (longest wait for the game 66 ms) | since start: 5, 123 ms
```

A long loading screen can cause one too: there the title itself stops mixing.

Once a minute there is also a summary, so that a report holding only the end of a log still says whether
the sound was well. Under 187.5 frames a second, the pump was held up.

```
[audio] 60 s: 187.7 frames/s in the last minute (187.5 is right), 144 ms ready | since start: 0 dropouts, 0 ms missing, 3 sounds declined | 2 of 320 contexts in use
```

A declined sound is one whose XMA context made no sense, so it was not decoded. It has an `[xma] ... DECLINED`
line of its own, and another when its context can play again. The contexts in use would show a leak.

## Checked

- `audio_reserve_test` (built with the runtime): the count is exact; stalls of 60 ms every 20 s and of 90 ms
  every second are not heard with the device's clock 200 ppm slow to 1.6% fast; the delay does not grow in an hour.
- In the title scene, SDL's silent `dummy` device, 45 s each, with `CZ_AUDIO_STALL_MS=60` (a 60 ms stall every
  5 s): 18 dropouts with the reserve at 0, none with it at 100 ms.
