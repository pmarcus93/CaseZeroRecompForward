# Filling the zombie stock when a level starts

Status (2026-12-26): the shorter search takes about a fifth off the long frame at a level
start. On by default on every platform, `CZ_SPAWN_SHORT_SEARCH=0` is the control. The frame is still long; spreading the fills is the next step. Measured on
macOS only.

## The frame

When a level starts, one frame computes for 150 to 185 ms. Most of it is the title filling its
stock of zombies: for each spawn mission a broadcast event (`sub_823A6310`) reaches
`cZombieWarehouse` (`sub_8240B3F8`, then `sub_82403E60`), which picks places and builds the
zombies. On the route measured here that is 21 fills in a row, 885 zombies, 1 to 24 ms a fill.

It is not a hitch a player sees (found 2026-12-26, after the change below): on the debug jump and
on a new game from the menu it falls while the loading screen is still up, about 50 frames before
the scene. In four recorded sessions a second one follows an area's teardown by 12.4 s every time,
which looks like the end of that area's load; no picture of it was taken.

## Picks nobody reads

`sub_823E1CF8` looks for each zombie's place in a loop of 32 turns: pick a random point in a
volume (`sub_82398668`), test it (`sub_82386808`). Once a point is good it stops testing but not
picking, and the later points are never read. Nearly every first point is good, so in 885 zombies
about 15,000 picks are thrown away.

`cpu/zombie_fill.cpp` leaves those out. The point used is the one the title would have used. Its
random generator is asked fewer times, so later zombies get other random places from the same
volumes. The two calls are recognised by the caller's stack frame and the local they are given,
because this build does not write the return address at every call.

## Measured (M4 Pro, boot to play, 30 fps, 720p, muted, two runs a side, same build)

| | off | on |
|---|---|---|
| all 21 fills | 160, 156 ms | 124, 124 ms |
| zombies made | 885, 885 | 885, 885 |
| computing in the whole frame | 185, 180 ms | 148, 147 ms |

`CZ_SPAWN_TRACE=1` prints one line per fill.

## What is left

The fills are separate calls, so one could run per frame, which would leave a longest step of
about 20 ms of filling. Not done. To settle first: the event and the warehouse are passed by
pointer and have to outlive the wait, a level can end before its fills are done, and nothing may
expect the whole stock on the first frame.
