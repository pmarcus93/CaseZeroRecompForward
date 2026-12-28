// The whole of Dear ImGui as one translation unit inside a namespace: see dear_imgui.h. The system
// headers its sources include must have been included before the namespace opens.
#include "dear_imgui.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif

namespace czimgui
{
#include "../thirdparty/imgui/imgui.cpp"
#include "../thirdparty/imgui/imgui_draw.cpp"
#include "../thirdparty/imgui/imgui_tables.cpp"
#include "../thirdparty/imgui/imgui_widgets.cpp"
#include "../thirdparty/imgui/imgui_impl_vulkan.cpp"
}
