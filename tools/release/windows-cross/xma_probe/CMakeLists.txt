# xma_probe.cpp with the runtime's decoder, against the ffmpeg in CZ_FFMPEG_PREFIX. Built
# with the Windows toolchain file and again without it, for the Linux reference
# (tools/release/windows-cross/steps.sh, step_ffmpeg_decode).
cmake_minimum_required(VERSION 3.20)
project(cz_xma_probe CXX)
set(CMAKE_CXX_STANDARD 20)
set(CZ_FFMPEG_PREFIX "" CACHE PATH "the ffmpeg to test")
set(audio "${CMAKE_CURRENT_SOURCE_DIR}/../../../../runtime/audio")
add_executable(xma_probe xma_probe.cpp "${audio}/xma_decoder.cpp")
target_include_directories(xma_probe PRIVATE "${audio}" "${CZ_FFMPEG_PREFIX}/include")
foreach(lib avcodec avutil)
    # MSVC-style ffmpeg installs its import libraries in bin/.
    find_library(${lib}_path ${lib} PATHS "${CZ_FFMPEG_PREFIX}/lib" "${CZ_FFMPEG_PREFIX}/bin" NO_DEFAULT_PATH REQUIRED)
    target_link_libraries(xma_probe PRIVATE "${${lib}_path}")
endforeach()
