# Building the Windows release on Linux: a plan

> **Status (2026-12-29): phases 0 to 5 passed on Linux, and one command builds the zip on
> Linux or a Mac; the Mac run and the Windows PC runs (phase 6) are owed.**
>
> Phase 0:
> `CZ_ACCEPT_MS_LICENSE=1 tools/release_build_windows_cross.sh probe` builds the image
> (clang 23.1.8, xwin 0.10.0), lays out CRT 14.44.17.14 and SDK 10.0.22621, and builds
> `tools/release/windows-cross/probe`, whose 10 checks all pass under Wine 9.0 with
> Microsoft's redist DLLs beside it. Three things were learned on the way, now in the
> script: xwin needs `--preserve-ms-arch-notation` for `/winsysroot` (its default `x86_64`
> folders leave lld-link with no `kernel32.lib`); LLVM's `.tar.zst` needs `zstd --long=31`;
> Wine 9.0's builtin `msvcp140_2.dll` lacks `__std_smf_hypot3`, so the Wine run uses the
> real redist DLLs (`WINEDLLOVERRIDES=...=n`).
>
> **Phase 1 passed on Linux too (2026-12-29); its Windows PC run is owed.**
> `tools/release_build_windows_cross.sh deps` pins SDL2 2.32.10 (VC zip), curl-for-win
> 8.24.0_4, Vulkan-Headers 1.4.350 and the loader's `vulkan-1.def` by SHA-256, makes
> `vulkan-1.lib` (265 entry points) with `llvm-dlltool`, and takes `dxcompiler.dll` from
> XenosRecomp. `tools/release/windows-cross/deps_probe` links and loads all four under
> Wine: 5 of 5 PASS. Learned: SDL2's headers need the runtime's `win_compat.h`
> (`_m_prefetch`), and curl's must NOT have it (it undefines `far`, which winsock2.h
> uses), the same split the runtime and XenonLive already have; Wine reaches Vulkan only
> through its X11 driver, so the Wine steps run under Xvfb, started by hand because
> `xvfb-run` as PID 1 hangs.
>
> **Phases 2 and 3 passed (2026-12-29).** `xenon` builds XenonUtils, fmt and xxhash from
> the patched XenonRecomp (mounted read-only) into `thirdparty/wincross/xenon-build`: x64
> COFF archives, the C++ two marked `RuntimeLibrary=MD_DynamicRelease`. `ffmpeg` runs
> `tools/build_ffmpeg_lgpl.sh` in its new cross mode (`CZ_FFMPEG_CROSS=win64`, 90 s):
> `avcodec-62.dll` imports only KERNEL32 and avutil, its embedded configure line passes
> the packager's licence check, and the 14 functions the runtime calls are exported. The
> import libraries land in `bin/`, ffmpeg's own layout for MSVC builds, which the
> runtime's CMake searches. Learned: configure needs `--host-cc=clang` (no gcc in the
> image); the DLL version resources need the SDK headers, passed by
> `tools/release/windows-cross/windres.sh` because "Windows Kits" has a space no make
> recipe survives; and make must run with `V=1`, or quiet mode exports a rewritten `AR`
> ("@printf ...") to `compat/windows/makedef`.
>
> **Phase 4 passed on Linux (2026-12-29); the Windows PC run is owed.** `runtime`
> regenerates `ppc/` (231 files, zero `jump outside function`, zero `ERROR:`, identical to
> another checkout's from the same commit), configures with releasing.md's Windows flags
> and builds `cz_runtime.exe` in 812 s on 3 cores of an Intel N150 (no cache). The exe
> is 29.9 MB, its ProductVersion is VERSION's, every import outside Windows is a DLL the
> zip stages or `vulkan-1.dll`, and `--smoke` under Wine prints "OK: every generated symbol
> resolved" over 58,287 mapping entries. ccache counted all 230 compiles as cacheable with
> clang-cl. A worktree has no game, so `CZ_GAME_ASSETS` names another checkout's `assets/`
> and the script links it. After rebasing onto master (#93, which leaves Windows compile
> commands unchanged), `CZ_RUNTIME_CLEAN=1` rebuilt the runtime from a cleaned directory in
> 41 s instead of 812 s: ccache hit 338 of 339 cacheable compiles (the miss is most likely
> `host/project_version.cpp`, whose build string names the commit); its 20 uncacheable
> calls had no input file. The exe passed the same checks and `--smoke`.
>
> **Phase 5 passed on Linux (2026-12-29).** `package` runs
> `tools/release_package_windows_cross.sh`, the PowerShell packager's twin, which writes
> `dist-wincross/CaseZeroRecompForward-windows-x86_64.zip` (23 MB): 127 imports checked,
> the blobs' header checks, the 26 + 2 x 18 icons, and `--smoke` on the staged exe under
> Wine. Against the published v1.5.1 zip (built natively): the same files, plus
> `msvcp140_2.dll` and `LICENSE.imgui`, which the PowerShell packager gained after v1.5.1;
> the exe's imports differ only by `MSVCP140_2.dll`, for the same reason; ffmpeg's DLLs are
> smaller (clang-cl, not cl) with the same imports. Two differences are kept on purpose:
> text files copied from the tree have LF line ends where the Windows checkout's git
> gives CRLF, and paths use `/` where Compress-Archive writes `\`. Learned: `ls | grep -q`
> under pipefail reports a present file as missing (SIGPIPE).
>
> **One command, and a Mac host (2026-12-29).** The phase subcommands were replaced by
> `tools/release_build_windows_cross.sh [--untagged] [release|probe]`, the twin of
> `release_build_linux.sh`: it checks what the build needs, runs `release_check.sh`,
> regenerates `ppc/` on the host, runs every other step in the container
> (`tools/release/windows-cross/steps.sh`), and checks the build string the game's log will
> print. `tools/release_build_all.sh` runs it after the Linux and macOS scripts and gathers the
> five files for `release_publish.sh`. What a Mac host needed, each fixed for both hosts:
> - **A case-insensitive disk.** The layout holds both `windows.h` and `Windows.h`, so the cache
>   moved from `thirdparty/wincross/` to a named volume (`cz-wincross`); the xwin step fails if
>   either file is missing. `thirdparty/wincross/` now keeps only the progress page and logs.
> - **bash 3.2 and BSD tools.** The host runs only the driver, the progress page (no
>   `$BASHPID`, no `date -d`) and XenonRecomp; zstd, tar, sha256sum and python run in the image.
> - **The build string.** The image had no git, so the exe called itself `v1.5.1-nogit`. It now
>   has git, and a worktree's common git folder is mounted read-only, as the Linux build does.
> - **Wine under Rosetta** is untried. `CZ_WINE=0` skips the Wine runs, each with a line saying
>   so; the packager's import check reads Wine's installed DLL folder, so it needs no Wine run.
>
> Tested on Linux from an empty volume (downloads seeded): `probe` passes both probes, and the
> release steps rebuild the zip. A full `release` run through the driver waits for the next
> version, because `release_check.sh` refuses to build v1.5.1 again (its tag exists), as the
> Linux script does. Owed: a run on the Mac.
>
> **Review (2026-12-29).** Five defects, each fixed in its own commit:
> - **One build tree for every checkout.** All are mounted at `/src`, and Ninja rebuilds a file
>   only when it is newer than its object (tried: new content, older date, "no work to do"), so a
>   second checkout's build could keep the first one's objects under its own build string. Each
>   checkout now has its own tree, named by its host path; its first build gets no ccache hits.
> - **`CZ_WINE=0` still ran Wine**: the packager booted a prefix its import check no longer needs.
> - **`echo "$big" | grep -q`** on the strings of `avcodec-62.dll` under pipefail: it passed by
>   timing. Here-strings now.
> - **A changed pin was ignored**: the toolchain steps were skipped on a marker file. They now
>   compare a stamp of the SDK, xwin, LLVM and CRT versions.
> - **podman could not write** to the checkout as `-u uid:gid` without `--userns=keep-id`.
>   Fixed, not tried: this machine has Docker only.

> **The Mac run, and a second review (2026-12-29).** On an M4 Pro with Docker Desktop, both
> probes and a full `release` run pass, Wine under Rosetta included: about 21 minutes from
> nothing on 3 cores, 10 of them the compile. The review found five more defects, each fixed in its own
> commit:
> - **`release_build_all.sh` emptied `CZ_RELEASE_DIR`**, whatever else it held. It now removes
>   only an older run's archives.
> - **The packager had its own copy of the SDL2 and curl versions**, so a new pin would have
>   shipped the old DLLs. `steps.sh` passes the folders.
> - **A new Vulkan pin was ignored** where an older one was laid out. The folder is now named by
>   its version.
> - **A new compiler left old objects in place.** Each build tree records its toolchain and is
>   started again when that changes.
> - **ffmpeg had never decoded anything.** `xma_probe` runs the runtime's decoder on the game's
>   music under Wine and compares it with a Linux build of the same source: 256 packets, none
>   refused, largest difference 1.5e-08.
>
> `CZ_CMAKE_ARGS` passes options to the runtime's configure, such as `-DCZ_PPC_PLAIN=OFF`.
> **Open:** the first tester on Windows reported what looked like a freeze at the Blue Castle and
> Dolby logos. The cause is not known, and no log has been seen yet.

The rest of this section is the plan as written. Each phase
> ends with an exit check; a phase is done when its check has been seen to pass, not when
> its commands ran without error text (`windows-build-setup.md`, the `>nul` trap).

## 1. The answer: yes, and the toolchain already allows it

The Windows build is not an MSVC build. The runtime and XenonUtils compile with
`clang-cl` and link with `lld-link` (`windows-build-setup.md` §4), and both are ordinary
LLVM tools that cross-compile by design: this machine already has `clang-cl`, `lld-link`,
`llvm-rc` and `llvm-lib` (LLVM 23.1.7). `ppc/` generation is already portable (it runs on
Linux today). What a Linux machine lacks is only the Microsoft-owned inputs:

1. the MSVC C/C++ runtime headers and import libraries (STL, vcruntime),
2. the Windows SDK headers and import libraries (`onecore.lib`, `dbghelp.lib`,
   `synchronization.lib`, `ole32.lib`, ...),
3. the redistributable MSVC runtime DLLs the zip ships,
4. clang's Windows compiler-rt (`clang_rt.builtins-x86_64.lib`), which Linux LLVM
   packages do not include,
5. three tools the packager calls: `dumpbin`, PowerShell's PE version reader and the
   ability to run the staged exe for the `--smoke` gate.

[xwin](https://github.com/Jake-Shadle/xwin) downloads items 1 and 2 from Microsoft's own
Visual Studio package manifest (the same packages the Build Tools installer fetches) and
lays them out for a case-sensitive file system, with the symlinks that make
`<Windows.h>` and `windows.h` both resolve (the runtime uses both spellings). Items 3 to 5
have answers in §3. Nothing here needs a Windows licence or a Windows machine to build;
a Windows machine is still needed to **accept** the build (§6), because Wine is not the
player's loader (gotcha 485: the first bundle passed every static check and died on its
first instruction).

## 2. Where it runs

A container, through `tools/release/container.sh` (Docker here; podman if installed), so
the toolchain is pinned and the host stays clean, like the Linux release legs. Proposed
files:

| file | what it is |
|---|---|
| `tools/release/windows-cross/Containerfile` | Ubuntu 24.04 + LLVM (pinned major, from apt.llvm.org), CMake, Ninja, nasm, Python 3, zip, xwin (pinned release binary, SHA-256 checked), Wine (gate only) |
| `tools/release/windows-cross/clang-cl.cmake` | the CMake toolchain file (§4) |
| `tools/release_build_windows_cross.sh` | the driver: check, fetch deps, build, package, gate, print SHA-256 |
| `tools/release_package_windows_cross.sh` | the packager's Linux twin (§5) |
| `thirdparty/wincross/` | gitignored cache: the xwin splat, compiler-rt, SDL2, curl, ffmpeg build, Vulkan import lib |

The repository path on this machine has a space and a non-ASCII character
(`Área de trabalho`); mounting it at `/src` in the container removes that variable from
every command line (the `-include`/`/FI` flags take absolute paths).

**Licensing.** The CRT and SDK are downloaded at build time under the licence xwin shows
(`--accept-license` is the user accepting it, the same terms as installing Build Tools).
They are never committed, never baked into an image that is pushed anywhere, and only the
redistributable DLLs leave the container, as they do today.

## 3. Every input, and where the cross build gets it

| input | Windows box today | cross build |
|---|---|---|
| MSVC STL/CRT, Windows SDK | Build Tools + SDK 22621 | `xwin splat --use-winsysroot-style`, pinned CRT and SDK versions matching the Windows box (read them there once with `cl` and the SDK folder name) |
| MSVC redist DLLs (`vcruntime140.dll`, `vcruntime140_1.dll`, `msvcp140.dll`, `msvcp140_2.dll`, `msvcp140_atomic_wait.dll`) | `VCToolsRedistDir\x64\Microsoft.VC143.CRT` | **solved in phase 0.** xwin does not splat the redist, but the manifest it cached lists `Microsoft.VC.<crt>.CRT.Redist.X64.base` (a `.vsix`, which is a zip) with its SHA-256; the script downloads it, checks the hash and extracts the five DLLs |
| `clang_rt.builtins-x86_64.lib` (and `clang_rt.profile-x86_64.lib` for PGO) | from winget's LLVM | from the official `clang+llvm-<ver>-x86_64-pc-windows-msvc.tar.xz` of the SAME version as the container's clang, copied into `$(clang -print-resource-dir)/lib/windows/`. CMake's glob (`runtime/CMakeLists.txt`, "compiler-rt builtins") then finds it with no CMake change |
| XenonUtils, fmt, xxhash (`.lib`) | XenonRecomp built with `clang-cl`, `MultiThreadedDLL` | the same sibling checkout, a second build dir `build-win` with the toolchain file, those three targets only. The Linux `build/` keeps producing `ppc/` |
| SDL2 2.32.10 | real SDL2, built with `cl` or libsdl.org's VC zip | `SDL2-devel-2.32.10-VC.zip` from libsdl.org, SHA-256 pinned. The packager already accepts its `lib\x64` layout. Building SDL2 from source under `clang-cl` is the known `strlen` failure (§4 of the runbook), so not attempted first |
| ffmpeg 8.1.2, XMA only, LGPL | `build_ffmpeg_lgpl.sh` under MSYS2 with `cl` | the same script with a new cross branch: `--toolchain=msvc --cc=clang-cl --ld=lld-link --ar=llvm-lib --nm=llvm-nm --target-os=win64 --arch=x86_64 --enable-cross-compile`, plus nasm. The packager's check for `--disable-everything` in the DLL still applies |
| libcurl | curl-for-win archive | the same archive, SHA-256 pinned, unpacked whole (its `dep\` licences are packaged) |
| Vulkan | Vulkan SDK (headers + `vulkan-1.lib`) | Vulkan-Headers at the SDK version, and `vulkan-1.lib` made with `llvm-dlltool` from Vulkan-Loader's `loader/vulkan-1.def`; passed as `-DVulkan_INCLUDE_DIR` / `-DVulkan_LIBRARY` |
| `dxcompiler.dll` | XenosRecomp's `thirdparty/dxc-bin` | the same file; already present in the local XenosRecomp checkout (`bin/x64/dxcompiler.dll`, `lib/x64/dxcompiler.lib`) |
| XenonLive, XenonLive_Launcher overlay | sibling checkouts | the same, compiled by the toolchain file |
| icon and version resource | `rc.exe` | `llvm-rc` (`CMAKE_RC_COMPILER`) |
| manifest embedding | `mt.exe` | `llvm-mt` (needs libxml2 in the LLVM build), or `lld-link /manifest:embed`. To check in phase 0 |

## 4. The toolchain file

One file, so every target (XenonUtils, ffmpeg's probe excluded, the runtime, xlive,
the overlay) sees the same flags:

```cmake
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(CMAKE_C_COMPILER clang-cl)
set(CMAKE_CXX_COMPILER clang-cl)
set(CMAKE_LINKER lld-link)
set(CMAKE_AR llvm-lib)
set(CMAKE_RC_COMPILER llvm-rc)
set(CMAKE_MT llvm-mt)
set(CZ_WINSYSROOT "" CACHE PATH "xwin splat in winsysroot style")
set(CMAKE_C_FLAGS_INIT   "--target=x86_64-pc-windows-msvc /winsysroot ${CZ_WINSYSROOT}")
set(CMAKE_CXX_FLAGS_INIT "--target=x86_64-pc-windows-msvc /winsysroot ${CZ_WINSYSROOT}")
set(CMAKE_EXE_LINKER_FLAGS_INIT    "/winsysroot:${CZ_WINSYSROOT}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "/winsysroot:${CZ_WINSYSROOT}")
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
```

`MSVC` is true for `clang-cl` in CMake, so the runtime's existing `if(MSVC)` branches
(`/FI`, `/EHsc`) apply unchanged. Configure flags are otherwise the ones in
`windows-build-setup.md` §6 and `releasing.md` (Windows), with paths under `/deps`.

## 5. The packager

`release_package_windows.ps1` cannot run as it is: it needs `VCToolsRedistDir`,
`dumpbin`, PE version info from `Get-Item`, a `System32` to check imports against, and a
native exe for `--smoke`. Rather than run PowerShell on Linux and stub each one, write
`release_package_windows_cross.sh`, the same steps with these substitutions:

| PowerShell step | Linux twin |
|---|---|
| `dumpbin -dependents` | `llvm-readobj --coff-imports` |
| exe ProductVersion vs `VERSION` | `llvm-readobj --coff-resources` on the version block, or a short Python reader |
| "part of Windows" via `System32` | an explicit allowlist of the system DLLs the exe and its DLLs import today (taken once from a native build's import list, in the script with that origin stated) |
| MSVC redist from `VCToolsRedistDir` | the redist package from §3 |
| `--smoke` on the staged exe | `wine cz_runtime.exe --smoke` (see §6 for what it can and cannot prove) |
| `Compress-Archive` | `zip -r`, same top folder name |
| `Get-FileHash` | `sha256sum` |

Everything else (licence checks on ffmpeg and curl, `prewarm.keys` and `vs_recipes.bin`
header checks, the 26 key chips, 2 x 18 pad icons, `cz_defaults.env`, `THIRD_PARTY.md`,
`PUT_YOUR_GAME_HERE.txt`, log cleanup) is copied step for step. Two packagers can drift,
so phase 5 adds a parity check: the file list of the cross zip equals the native zip's.

## 6. Phases, each with its exit check

Prediction for the whole effort, stated before any of it runs: **the cross-built exe has
the same import set as the native one, passes `--smoke` on the Windows laptop, and the
crowd route's median frame time is within that machine's noise floor of the native build
from the same tag.**

| # | phase | exit check |
|---|---|---|
| 0 | **Probe.** Container image, xwin splat, compiler-rt copied. Build a 20-line probe that calls `VirtualAlloc2`/`MapViewOfFile3` (linked from `onecore.lib`), `WaitOnAddress`, throws one exception under `/EHsc`, does one `__int128` division, and carries an `.rc` version block | runs under Wine and on the Windows laptop, prints its results, and `llvm-readobj` shows the version block. Settles `llvm-mt` vs `/manifest:embed` |
| 1 | **Dependencies.** SDL2 VC zip, curl-for-win, Vulkan headers + `vulkan-1.lib`, DXC, MSVC redist package; all SHA-256 pinned in the driver | each file's hash matches; the redist DLLs' version equals the CRT version the probe linked |
| 2 | **XenonUtils.** `build-win` of the patched XenonRecomp, three libraries | the three `.lib` files exist and `llvm-lib /list` shows COFF objects |
| 3 | **ffmpeg.** Cross branch in `build_ffmpeg_lgpl.sh` | `avcodec-62.dll` contains `--disable-everything` and no `--enable-gpl`; its exports include the 14 functions the script's header lists |
| 4 | **Runtime.** Configure and build with `-k 0`, so one run lists every failure | `cz_runtime.exe` links; `llvm-readobj --coff-imports` lists only staged DLLs, `vulkan-1.dll` and allowlisted system DLLs |
| 5 | **Package.** The Linux packager | zip builds; parity with the last native zip's file list; `wine cz_runtime.exe --smoke` prints `OK: every generated symbol resolved` |
| 6 | **Acceptance on Windows.** Copy the zip to the laptop | `--smoke` passes there; first-run flow on an account without the dev tree; reach the title and gameplay; `tools/windows/crowd_ab.ps1` native vs cross, alternated, several runs a side, null comparison first (`measurement.md`) |
| 7 | **Docs.** `windows-build-setup.md` gets a cross-build section; `releasing.md`'s "what is built where" table gains the Linux row for Windows | the table says one Linux box can build Windows and Linux |

Phase 6 is the gate. The Wine smoke in phase 5 is a convenience: it proves the image
links and every symbol resolves, not that Windows' own loader and kernelbase accept the
exe, and Wine's coverage of the placeholder-mapping API (`MapViewOfFile3`) may not match
Windows. If Wine fails there and Windows passes, the Wine gate is narrowed to the import
check, and that is recorded.

## 7. Risks and open questions

- **Compiler drift.** The native build uses whatever LLVM winget installed. Pin the
  container's LLVM major to the laptop's (`clang-cl --version` there) for the first A/B,
  or the perf comparison has two variables.
- **CRT/SDK versions.** Pin xwin's `--crt-version`/`--sdk-version` to the laptop's
  (VC143, SDK 22621 per the runbook). A newer STL could add a redist import the packager
  does not stage (the v1.2.0 `msvcp140_atomic_wait.dll` near-miss); the import check
  catches that, which is why it stays.
- **SDL2 prebuilt.** The runbook's principle is "the same sources as Linux". The VC zip is
  the same SDL2 version built by libsdl.org; record that difference in
  `windows-build-setup.md` §7 rather than hide it.
- **ffmpeg's configure under clang-cl** is expected to work (it probes clang-cl as an
  MSVC-style compiler) but is the step most likely to need a flag or two.
- **Build time.** This machine has 4 cores and 15 GB; compiling 228 recompiled TUs under
  `clang-cl` will be slow and memory-bound. `ccache` in the container cache (as the
  oldbase legs do), and `-j` capped by memory.
- **PGO.** If the Windows release uses `CZ_PPC_PGO`, the profile must come from the same
  clang version; `clang_rt.profile-x86_64.lib` comes from the same LLVM archive as the
  builtins.

## 8. Alternatives considered

- **msvc-wine** (real `cl.exe` under Wine in a container): closest to the native tree and
  the fallback if SDL2 must be built from source, but heavier and slower, and the runtime
  does not use `cl` anyway.
- **llvm-mingw / MinGW-w64:** a different C++ runtime and ABI from what has shipped; it
  would make the cross build a different product. Acceptable only for the C-ABI DLLs
  (curl-for-win already is one).
- **Windows containers:** need a Windows host. Not possible here.
- **A Windows VM on this machine:** works, but it is the native build in a box, needs a
  Windows licence and more memory than this machine has spare.
