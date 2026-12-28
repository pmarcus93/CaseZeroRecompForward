# The live tuning panel

For development: change what a run is made of while it runs, compare two sets of values in the
same scene, and keep sets by name. It exists because every value here used to cost a restart
and a walk back to the same place, by which time nobody remembers how the last one felt.

It is off for players. `CZ_LIVE_PANEL=1` turns it on; without it F5 does nothing.

## Using it

```
F5            open and close
Shift+F5      switch between side A and side B, open or closed
arrows, Enter, or the mouse (click left or right of a value, or the wheel)
```
While it is open the keyboard and the mouse are the panel's and the game gets neither. **The
controller stays with the game**, so a value can be changed while playing.

| row | takes effect |
|---|---|
| frame cap, VSync, zombie and world detail, shadows, field of view, quick camera | at once |
| resolution | on Enter, as in the settings menu |
| frames in flight | at the next frame, with one short stall |
| anti-aliasing | after a restart: the EDRAM image and every pipeline state their sample count. SAVE TO MY SETTINGS first, because a restart reads the file |

An environment variable that pins a value (`CZ_FPS_CAP`, `CZ_VK_RES`, ...) still wins over it.

**Your settings file is not touched.** What the panel sets is in force and is not written,
not even by a later save of something else (F6, the settings menu). SAVE TO MY SETTINGS writes
it; BACK TO MY SETTINGS returns to what the file holds. Frames in flight is not a setting, so
it is not saved there.

**Sides A and B.** Each holds a full set of values and its own numbers: the median and 99th
percentile frame time, and the input delay (`input-delay-timer.md`). The panel starts on A;
the first switch makes B a copy to change. After a switch or a change nothing is counted until
two seconds and thirty frames have passed, because the frames in flight were made with the old
values. Nothing is counted while the panel is open either: drawing it costs frame time.
Changing a value clears that side's numbers. The log has a line for each switch.

**Presets** are named sets in `live_panel_presets.txt`, next to the settings file.

With the panel closed, NUMBERS WHILE PLAYING shows the side in force and the input delay in the
top right corner. It is drawn in both sides alike, so it does not favour one.

## How it is built

`runtime/host/live_panel.*`. No guest address, so another port takes the file as it is.

- **The rows are the settings menu's own** (`host/settings_menu.h`), pressed through the same
  `Press()`: one place holds a row's name, range and steps.
- **Values not saved:** `Settings_Unsaved` (`host/settings.h`). `settings_menu_test` checks it.
- **Frames in flight** was read once at startup, because it divides the per-frame arenas and is
  the size of the frame ring. With the panel on, the renderer makes the buffers for the most
  there can be (3), and a change retires every frame still out, waits for the GPU and restarts
  the ring (`ApplyFramesInFlight`). Without the panel nothing more is allocated. An instrument
  that needs one frame in flight locks the row.
- **Drawing: the project's own rectangles and 5x7 font, not Dear ImGui.** ImGui would bring
  better widgets, and it is MIT. But here it comes only with the optional XenonLive overlay, it
  would need its own Vulkan backend beside the swapchain copy, and this panel is one list. The
  existing path (F4, the settings panel) already draws lists, takes the mouse and scales to the
  window. Nothing was added, so there is no licence to record. If the panel grows into an
  editor with graphs and windows, that is the time to change.

`CZ_LIVE_PANEL_KEYS=START_S:KEY,KEY,...` presses its keys on its own, two a second (SDL key
names, `S-F5`, `WAIT`), through SDL's event queue. It is how the panel is checked without a
person.
