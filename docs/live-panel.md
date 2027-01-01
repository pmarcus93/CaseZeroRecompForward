# The live tuning panel

For development: change what a run is made of while it runs, compare two sets of values in the
same scene, and keep sets by name. It exists because every value here used to cost a restart
and a walk back to the same place, by which time nobody remembers how the last one felt.

It is off for players. `CZ_LIVE_PANEL=1` turns it on; without it F5 does nothing.

## Using it

```
F5            open and close (Escape closes too)
Shift+F5      switch between side A and side B, open or closed
```
A PlayStation controller's touchpad does the same: a press opens the panel and then clicks, one
finger moves the pointer, two scroll, and a press with two closes. iPadOS shows no pointer for
it, so the panel draws one.

Three windows, "Live panel", "Numbers" and "Graphs", used with the mouse, or with the arrows, Space and Tab.
Drag a title bar to move one and its corner to resize it; where they were left is kept in
`live_panel_layout.ini`, next to the settings file.

While it is open the keyboard and the mouse are the panel's and the game gets neither. **The
controller stays with the game**, so a value can be changed while playing. The touchpad is the
exception, because the game does not know it.

| row | takes effect |
|---|---|
| frame cap, VSync, zombie and world detail, shadows, field of view, quick camera, camera follow, ultrawide cutscenes, brightness, shadow bias, mouse sensitivity | at once |
| resolution | when picked, with one short stall |
| frames in flight | at the next frame, with one short stall |
| anti-aliasing | after a restart: the EDRAM image and every pipeline state their sample count. "Save to my settings" first, because a restart reads the file |

An environment variable that pins a value (`CZ_FPS_CAP`, `CZ_VK_RES`, ...) still wins over it.

**Your settings file is not touched.** What the panel sets is in force and is not written,
not even by a later save of something else (F6, the settings menu). "Save to my settings" writes
it; "Back to my settings" returns to what the file holds. Frames in flight, camera follow and
ultrawide cutscenes are not settings, so they are not saved there.

**Sides A and B.** Each holds a full set of values and its own numbers: the median and 99th
percentile frame time, and the input delay (`input-delay-timer.md`). The panel starts on A;
the first switch makes B a copy to change. After a switch or a change nothing is counted until
two seconds and thirty frames have passed, because the frames in flight were made with the old
values. Nothing is counted while the panel is open either: drawing it costs frame time.
Changing a value clears that side's numbers. The log has a line for each switch.

**Presets** are named sets in `live_panel_presets.txt`, next to the settings file.

With the panel closed, "Numbers while playing" shows the side in force and the input delay in the
top right corner. It is drawn in both sides alike, so it does not favour one.

**Camera follow** is how fast the picture turns to where the stick aims it. 1 is the title's own
20% of the way a frame. At N the rest of the way shrinks by 0.8^N a frame: measured 0.956, 0.800
and 0.328 at 0.2, 1 and 5. It multiplies whatever quick camera does.

**Ultrawide cutscenes** is for a resolution wider than 16:9. On, the default, fills the width; off
shows only the 16:9 picture the scene was made for, between black bars. The zoom is the same, so
Shift+F5 compares the two in the middle of a shot. At the sides, look for objects that come and go
and for people waiting for their cue: the title draws for its own 16:9 view.

**The Game tab** changes the game itself, and nothing in it is saved to the settings.
- *Time of day* holds the hour the lighting uses. The mission clock runs on.
- *The studio's debug switches* are the title's own, the ones in the F4 menu, with a search. The
  title reads them as it runs, so they act at once, but a switch that only matters at a load waits
  for the next one. An unlock can reach a save.

**The Values tab** searches the title's own named values: numbers and flags its objects read from
text files, 1,073 names and some 62,000 values in the Case 0-2 street. A name is one row, because
every item or character has its own copy; open it for each one. A row whose copies differ cannot be
changed as a whole. Many values are read once, as their object is made, and changing those does
nothing. With no text it lists the ones seen to act at once (`kTried` in `cpu/live_values.cpp`:
the field of view and the camera's distance so far) and what you changed. A wrong value can crash
the game. A value leaves the list when its object goes (the file says how that is known).

**The Memory tab** shows the title's heaps: used, free now, and the least free since the panel first
asked. The title carves them all at boot out of one fixed block, so a full one cannot borrow from
another. Many are made exactly as large as the one thing they hold and are always full. Red is one
that changes as you play and is over 95% used. A sample is taken once a second on the title's own
thread, under its heap lock.
- *Over time* draws an area for the last 2, 10 or 30 minutes; click a name in the table to add or
  remove one. The top is full. A steady climb is something that is never given back, a drop at a
  yellow line is an area change, and a flat line at the top is an area made to be full. It is kept
  from the start of the run, open or not.
- *No room* counts what did not fit. **Left out**: the title looked, had no free piece big enough
  for a texture, and went on without it. **Failed**: its allocator returned nothing, and the title
  crashes on that. The log has `[gameheap]` for both, the first six textures left out only.
  `CZ_TEXTURE_REFUSE=N` is the control for the first (`instruments.md`). Without it no texture has
  been seen left out yet: not in short runs of Case 0-2 with the SW Texture heap 96 MiB smaller,
  nor at world detail 4 and zombie detail 5 with the heap as it ships (8.9 MB free at the lowest).
- *The port* is our own side: what is free of the 512 MB that stand for the console's memory, the
  process, and the textures and graphics memory of the `[mem]` log line.

**The Scene tab** says where Chuck is, what is in the picture and what is being read.
- The zone is the one with the smallest piece of scenery around him. The title keeps every zone of a
  level loaded and no "current" one that we know of, so this is our reading, and where two meet it
  can name either.
- The zombie counts are the title's own, by the model it draws them with (`lod-and-quality-options.md`).
- "Write to the log" writes the position, the zone, the draws and the mission clock in one line, to
  find a place again.

**The Hitches tab** lists the last long frames and what happened around each: the title's own frame
and which of its parts grew, new shaders, textures, files, the GPU, an area with no room, and what
was changed here. Long is half as long again as the median of the last 120 frames, and 5 ms longer.
**Around is not because of**: the list names suspects, `CZ_HITCH_LOG` and an A/B settle it. It is
kept while the panel is closed, which is the way to use it: play, feel one, press F5. Each is also a
`[longframe]` line in the log. On a Mac the first line says whose fault it was: the game or renderer
handed the frame over late, the GPU finished it late, or it was ready in time and the system showed
it late (`present-pacing.md` §10).

**Performance panel** has the F6 panel's size (off, frame rate, with the graph, full), position, layout and opacity, and on a Mac Apple's
Metal overlay. They are settings like the others, so they stay unsaved until "Save to my settings".

**Graphs** run while the panel is open, unlike the numbers, so a value's effect shows as it is
changed. Yellow lines mark where something changed or the side switched. Pause holds the picture.
- *Frame time*, the last 10 or 30 seconds, from the same samples as the F6 panel: the display's
  times where the machine gives them ("As displayed"), else the time between present calls ("As
  presented"). The lines are whole refreshes of the screen. Red is a frame half as long again as
  the median. Each column is the longest frame in it, so a hitch cannot fall between two pixels.
- *Input delay*, the last 40 presses, each split into its steps. A step that could not be measured
  has no colour, so a shorter bar is not always a faster press: point at it for its numbers.

## How it is built

`runtime/host/live_panel.*`. No guest address, so another port takes the file as it is. What it
reaches inside the game goes through `runtime/cpu/live_guest.h`, which names the files behind it.

- **The values are the settings menu's own rows** (`ScaleOf`, `ValueText` and `PutValue` in
  `host/settings_menu.h`): one place holds a row's range, steps and texts.
- **Values not saved:** `Settings_Unsaved` (`host/settings.h`). `settings_menu_test` checks it.
- **Frames in flight** was read once at startup, because it divides the per-frame arenas and is
  the size of the frame ring. With the panel on, the renderer makes the buffers for the most
  there can be (3), and a change retires every frame still out, waits for the GPU and restarts
  the ring (`ApplyFramesInFlight`). Without the panel nothing more is allocated. An instrument
  that needs one frame in flight locks the row.
- **The long frames** are `host/hitch_list.*`. They look at the pacing samples and, for a freeze the
  display's samples leave out (over 100 ms), at the present calls. The title's part comes from the
  hitch recorder (`cpu/hitch_recorder.*`), which this panel switches on without its file.
- **A texture left out never reached the allocator**, so the `[gameheap]` line, which hooks a failed
  assert, could not see it. `sub_827CEE78` makes a streamed texture, asks for the largest free piece
  first and returns 0 when that is too small. What transfers: "no allocation failed" and "nothing
  was refused" are two questions.
- **Drawing: Dear ImGui 1.93.1** (MIT, `runtime/thirdparty/imgui`, recorded in
  `THIRD_PARTY.md`). The first version used the project's own rectangles and 5x7 font, which was
  enough for one list and said it would change if the panel grew windows and graphs. It is about
  to, so it did.
- **Its own copy, in the namespace `czimgui`** (`host/dear_imgui.h`). The optional XenonLive
  overlay links another version of the same library. Two copies with the same names in one
  program do not fail to link: the linker takes each function from whichever comes first, and one
  version's code then reads the other's structures. Ours is compiled as one file inside a
  namespace, with every system header included before it opens. The panel depends on neither the
  overlay nor anything online.
- **Drawn last over the finished frame** by `gpu/imgui_layer.*`, with dynamic rendering, on the
  thread that records the frame. Dear ImGui is not thread-safe, so the window thread only queues
  the keys and the mouse. Drawing into a swapchain image needs a usage bit the game does not
  otherwise ask for, so only a run with this panel or the performance panel (F6) asks for it.
- **With no window** (`CZ_NO_WINDOW=1`) it is drawn on a copy of the frame, and the picture
  instruments (`CZ_VK_FRAME_DUMP`) read that. That is how it is checked.

`CZ_LIVE_PANEL_KEYS=START_S:STEP,STEP,...` uses it on its own, two steps a second, with a window or
without. A step is an SDL key name (`S-F5` is Shift+F5), `@X/Y` (move the pointer there, in window
points, 1280x720 without a window), `HOLD`, `DROP` or `CLICK` (the left button), `"TEXT` (typed) or
`WAIT`. `~X/Y` slides a finger on the touchpad by that many hundredths of it, `PRESS` and `PRESS2` press
it with one finger or two, and `P-A`, `P-B`, `P-UP`, `P-DOWN`, `P-LEFT` and `P-RIGHT` hold a controller button
for one step (with a window only). For example `12:F5,WAIT,@84/277,HOLD,@150/277,DROP` drags the zombie detail slider.
