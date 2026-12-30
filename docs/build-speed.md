# Making the build faster

Most of a build is the recompiled image: 228 generated C++ files, 25.6 MB of machine code. They
change only when `ppc/` is regenerated, yet every new build directory used to compile them again.

## What the build does

- **With `ccache` installed** (`brew install ccache`, or your distribution's package), CMake
  compiles through it by itself. A file whose compiler, flags and source have not changed is
  copied from the cache. `-DCZ_COMPILER_CACHE=OFF` turns this off, and `CCACHE_DISABLE=1` skips
  the cache for one command.
- **Across git worktrees** the image is shared too (below).
- **Without it**, the image uses a precompiled header (`-DCZ_PPC_PCH=OFF` turns it off).
- **On Windows neither is used.** They have not been tested with a native `clang-cl` build.
  The cross build on Linux (`windows-cross-build-plan.md`) sets ccache as its own launcher
  with `clang-cl`: a cleaned rebuild took 41 s instead of 812 s, 338 of 339 compiles hit.

The Linux release container has its own `ccache` settings (`releasing.md`) and keeps them.

## Measured

The `ppc_image` target alone, M4 Pro, Apple clang 21, `-j4`, one run each, 2026-12-29:

| setup | first build | same directory, cleaned | a second build directory |
|---|---|---|---|
| neither | 81 s | not measured | not measured |
| precompiled header | 66 s | not measured | not measured |
| **`ccache`** | 87 s | 1 s | 1 s |
| both, with ccache told to accept it | 80 s | 3 s | 81 s |

With the image already cached, a full Steam Deck configuration built after a desktop one took
372 of its 375 objects from the cache: `CZ_DECK_DEFAULTS` is now set only on `settings.cpp`,
the one file that reads it.

The code is the same in every row: each section of all 228 objects, debug information and unwind
tables aside, was compared with the first row's, and none differed.

## Why not both

`ccache` refuses a file that uses a precompiled header ("Could not use precompiled header", 232 of
363 compiles in the first attempt), so turning both on switches the cache off for exactly the files
that matter. It can be told to accept them (`CCACHE_SLOPPINESS=pch_defines,time_macros` and
clang's `-fno-pch-timestamp`), but then every new build directory misses. That is the case that
counts here: a release compiles the image in two directories, and the Deck in two more.

`CCACHE_NOHASHDIR=1` is what lets a second directory hit. With `-g` the directory is part of the
key otherwise. The cost is that debug information may name the directory that compiled the file first.

## Across git worktrees

A worktree is a different source path, so by itself it takes nothing from the cache: 0 of 3 files tried. For the image, the
build therefore also sets `CCACHE_BASEDIR` to the checkout, which makes ccache treat the paths inside it as relative. A second
worktree then took all 228 files from the cache in 1 s, and their code was the same as in a build without the cache, compared
as above (M4 Pro, 2026-12-30).

It needs the same `ppc/`, and the build directory in the same place in both worktrees, such as `runtime/build`. The runtime's
own files are left out: their debug information would name the other worktree, and a debugger would open the wrong copy.

## Rejected: less debug information on the image

`-gline-tables-only` took the first build from 81 to 56 s and `-g0` to 50 s, but both change the
code of the same 15 of the 228 files (gotcha 654). With a cache there is little left to save.
