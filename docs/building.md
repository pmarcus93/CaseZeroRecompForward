# Building Case Zero Recomp Forward

A build needs your own game package and sibling checkouts of the patched recompilers
([patches/README.md](../patches/README.md)). After unpacking the game and generating `ppc/`
as [CLAUDE.md](../CLAUDE.md) says:

```
python3 tools/gen_import_stubs.py
cmake -S runtime -B runtime/build -G Ninja
cmake --build runtime/build
./runtime/build/cz_runtime --smoke
```

- [Windows](windows-build-setup.md) and [macOS](macos-build-setup.md): the toolchain.
- [docs/gotchas.md](gotchas.md): where to start if you are porting a *different* Xbox 360 game
  with the same tools.
- [Faster builds](build-speed.md).
- [iPad](ipad.md): build it on your own Mac and sideload it.
