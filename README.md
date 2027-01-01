# Case Zero Recomp Forward

Play **Dead Rising 2: Case Zero** (Capcom / Blue Castle Games, 2010), the Xbox 360 exclusive
prologue to Dead Rising 2, as a native program on Windows, Mac, Linux and the Steam Deck.

[wivi514](https://github.com/wivi514) made the
[original port](https://github.com/wivi514/Dead_Rising_2_Case_Zero_Xenon_Recomp), which ended at
v1.1.3. Recomp Forward picks it up from there, to make it faster, smoother and easier to use.

**[Download](../../releases)** · **[How to install](docs/install.md)** · **[Controls and help](docs/playing.md)** · **[What's new](CHANGELOG.md)**

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

**No game data is included**: you need your own copy. This project is not affiliated with, or
endorsed by, Capcom or Microsoft.

## What Recomp Forward adds

We focus a lot on the **macOS version**, for Apple Silicon. Most improvements are on every system.

### Speed and smoothness

- **Faster crowds**, the heaviest scenes in the game.
- **Even motion.** Frames are timed to your screen, and the frame cap offers only rates it can show
  evenly.
- **Shorter hitches** when menus open and new areas appear.

### Menus and tools

- **A new launcher and settings menu**, the same settings in both, with a mouse, keyboard or
  controller.
- **A guided install**: choose your game package or drop it on the window.
- **A performance panel** (F6): only the frame rate, the frame rate with a live graph, or everything,
  with CPU and GPU load, memory, and the time each part of the game takes.

### Controllers

- **PlayStation and Nintendo Switch Pro button icons** in the game's prompts, next to the Xbox ones.
- **A quick camera** option, for frame rates below 60 fps.

### Fixes

- The game no longer freezes when left idle on Apple Silicon.
- Chuck no longer smears across the screen when the camera is close to him.
- Cutscenes on ultrawide screens show the whole height of every shot.
- Textures from places you have left no longer pile up in graphics memory.

[CHANGELOG.md](CHANGELOG.md) has everything, with measurements.

## From the original port

The **whole game**, start to finish, with the Xbox 360's own audio, is wivi514's work. So are 60 fps,
21:9 ultrawide, zombies and buildings in detail from further away, keyboard and mouse controls, and
the level cap of 50 instead of 5. If it made your day,
[sponsor wivi514](https://github.com/sponsors/wivi514).

It is not an emulator: the game's code was translated ahead of time with
[XenonRecomp](https://github.com/hedge-dev/XenonRecomp) and
[XenosRecomp](https://github.com/hedge-dev/XenosRecomp), and runs on a purpose-built engine with a
Vulkan renderer.

## Good to know

- **No online play**, and no plans for it. For online co-op, use the original v1.1.3 through the
  [XenonLive launcher](https://github.com/wivi514/XenonLive_Launcher).
- **Small picture differences** remain, such as dimmer highlights and some signs that pop in and out.
  None stop you playing ([known issues](docs/playing.md#known-issues)).

## More

- [Building it yourself](docs/building.md), and [lessons for porting other Xbox 360 games](docs/gotchas.md)
- [For speedrunners](docs/speedrunning.md): load removers and autosplitters
- [iPad](docs/ipad.md): experimental, with no download
- [Case West Recomp Forward](https://github.com/pmarcus93/CaseWestRecompForward): the epilogue, ported the same way

## Credits and licensing

- **[wivi514](https://github.com/wivi514)**: the original port and its documentation.
- **[pmarcus93](https://github.com/pmarcus93)**: everything after v1.1.3.
- **[hedge-dev](https://github.com/hedge-dev)**: XenonRecomp and XenosRecomp, and UnleashedRecomp,
  which proved the approach. No GPL code is copied.

This repository's own code is under **PolyForm Noncommercial 1.0.0** (`LICENSE`), which allows
non-commercial forks. `THIRD_PARTY.md`, in every download, lists the other components and
their licenses. Dead Rising 2: Case Zero is © Capcom Co., Ltd.
