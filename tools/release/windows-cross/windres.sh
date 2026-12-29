#!/usr/bin/env bash
# llvm-windres for ffmpeg's cross build (tools/build_ffmpeg_lgpl.sh, CZ_FFMPEG_CROSS=win64),
# with the Windows SDK's headers on its preprocessor's include path.
#
# WHY A WRAPPER. ffmpeg compiles a version resource into each DLL (libavcodec/avcodecres.rc
# includes <windows.h>), and llvm-windres preprocesses it with clang, which knows nothing
# of the xwin layout. The include directories sit under "Windows Kits", whose space no
# make recipe survives: ffmpeg expands $(WINDRES) unquoted. A wrapper keeps the paths out
# of make entirely.
set -euo pipefail
root=${CZ_WINSYSROOT:-/winsysroot}
sdk=$(ls -d "$root/Windows Kits/10/Include/"*/ | head -1)
vc=$(ls -d "$root/VC/Tools/MSVC/"*/include | head -1)
args=(--preprocessor-arg=--target=x86_64-pc-windows-msvc)
for d in "$sdk/um" "$sdk/shared" "$sdk/ucrt" "$vc"; do
    args+=("--preprocessor-arg=-isystem$d")
done
exec llvm-windres "${args[@]}" "$@"
