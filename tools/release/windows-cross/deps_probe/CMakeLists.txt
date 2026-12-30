# The phase 1 probe (deps_probe.cpp). Each library is found the way runtime/CMakeLists.txt
# finds it, so a lookup that fails here would fail there:
#   SDL2    find_package(SDL2) under CZ_SDL2_PREFIX (libsdl.org's VC zip carries sdl2-config.cmake)
#   Vulkan  find_package(Vulkan) with Vulkan_INCLUDE_DIR / Vulkan_LIBRARY given
#   curl    find_package(CURL) with CURL_INCLUDE_DIR / CURL_LIBRARY given (releasing.md, Windows)
cmake_minimum_required(VERSION 3.20)
project(cz_cross_deps_probe CXX)

set(CZ_SDL2_PREFIX "" CACHE PATH "SDL2 prefix")
list(PREPEND CMAKE_PREFIX_PATH "${CZ_SDL2_PREFIX}")
find_package(SDL2 REQUIRED)
find_package(Vulkan REQUIRED)
find_package(CURL REQUIRED)

# SDL2main is left out on purpose: the runtime links it only on iOS, and its main.cpp
# includes SDL_main.h only there. This probe's main shares a file with SDL.h, which on
# Windows would rename main to SDL_main, so SDL_MAIN_HANDLED keeps it main.
add_executable(cz_cross_deps_probe deps_probe.cpp curl_check.cpp)
target_compile_definitions(cz_cross_deps_probe PRIVATE SDL_MAIN_HANDLED NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(cz_cross_deps_probe PRIVATE SDL2::SDL2 Vulkan::Vulkan CURL::libcurl)
# The runtime's own force-include (runtime/CMakeLists.txt, /FI win_compat.h), which among
# other things claims SDL_endian.h's _m_prefetch guard: without it clang 23 rejects SDL2's
# headers ("definition of builtin function '_m_prefetch'", seen here 2026-12-29).
# Only on deps_probe.cpp: curl_check.cpp is compiled the way XenonLive's client is.
set_source_files_properties(deps_probe.cpp PROPERTIES COMPILE_OPTIONS
    "/FI${CMAKE_CURRENT_SOURCE_DIR}/../../../../runtime/host/win_compat.h")
