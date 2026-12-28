#pragma once
// DEAR IMGUI (thirdparty/imgui, MIT), IN A NAMESPACE OF ITS OWN.
//
// The optional XenonLive overlay (kernel/xlive_overlay_glue.cpp) links its own copy, of another
// version. Two libraries with the same names in one program do not fail to link: the linker takes
// each function from whichever it meets first, and the structures of one are then read by the
// code of the other. So ours is compiled whole inside `czimgui` (host/dear_imgui.cpp) and this
// header declares it there. Whatever system headers imgui.h wants must come first, outside.
#include <assert.h>
#include <float.h>
#include <stdarg.h>
#include <stddef.h>
#include <string.h>

#include <vulkan/vulkan.h>

#define CZ_IMGUI_IN_NAMESPACE
#define IMGUI_DISABLE_OBSOLETE_FUNCTIONS
#define IMGUI_DISABLE_DEMO_WINDOWS
#define IMGUI_DISABLE_DEBUG_TOOLS
#define IMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS
#define IMGUI_DISABLE_WIN32_DEFAULT_CLIPBOARD_FUNCTIONS
#define IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS
#define IMGUI_DISABLE_SSE
#define IMGUI_DEFINE_MATH_OPERATORS

namespace czimgui { struct ImNewWrapper; }
inline void* operator new(size_t, czimgui::ImNewWrapper, void* ptr);
inline void operator delete(void*, czimgui::ImNewWrapper, void*);

namespace czimgui
{
#include "../thirdparty/imgui/imgui.h"
#include "../thirdparty/imgui/imgui_impl_vulkan.h"
}

inline void* operator new(size_t, czimgui::ImNewWrapper, void* ptr) { return ptr; }
inline void operator delete(void*, czimgui::ImNewWrapper, void*) {}
