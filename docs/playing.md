# Playing Case Zero Recomp Forward

## Controls

- **PlayStation, Xbox and Nintendo Switch Pro controllers**, each with its own button icons in the
  game's prompts. The game recognizes the one you connect, or you can choose the layout
  in the settings menu. The exception is the game's controls screen, which still shows the
  original Xbox 360 controller.
- **Other controllers** that SDL recognizes work too, and vibration is supported.
- **Keyboard and mouse**, with the Dead Rising 2 PC scheme: WASD to move, mouse to look,
  left-click attack, right-click aim, Space jump, E to use or pick up, Tab for the map, 1/3 to
  cycle items, arrow keys for the d-pad. Prompts follow whichever you touched last.

You can also [change the keys](keyboard-map.md).

## Settings worth knowing

- **On a 21:9 ultrawide screen**, set Field of View to at least **+10**, or Chuck looks stretched.
- **Zombie Detail, World Detail and Shadow Bias** can show zombies, buildings and shadows from much
  further away than the Xbox did.
- **The intro logos** can be skipped.
- **F6** shows the frame rate. Press it again to add the frame graph, again for the full performance
  panel, and once more to turn it off.

## If something goes wrong

The `README.md` in the download has a troubleshooting section. To report a bug, open an
[issue](https://github.com/pmarcus93/CaseZeroRecompForward/issues) and attach `cz_runtime.log`,
which is beside the `assets` folder. For a picture problem, press **F9** when you see it and attach the files it saves. The log says where
they are, on its last `[bugreport]` line.

### Known issues

None of these stop you playing. The [developers' list](open-items.md) has the details.

- Some highlights are dimmer than on the Xbox.
- Some rooftop props and signs pop in and out at a distance, and the "LAS VEGAS 46" sign can
  show holes while the camera moves.
- On an ultrawide screen, the slot machines have black bars at the sides.

## Debug menu (optional)

The game still carries its developers' own menu. Start the game with `--debug-menu`, then press
**F4** for the menu, or **F2** at the title screen to jump to any case or mission. The `README.md` in the
download explains how to do that on each system.

Some entries do nothing, and a few can leave the game in a strange state. Back up a save you care
about first.
