# Dear ImGui 1.93.1

MIT, Copyright (c) 2014-2026 Omar Cornut (`LICENSE.txt`; the fonts and stb it carries: `LICENSE-PARTS.txt`). From
https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
(SHA-256 `ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af`), without the demo,
the examples and every backend but Vulkan's.

One change, marked `CZ:` in `imgui.h`: its two placement operators are left out when
`CZ_IMGUI_IN_NAMESPACE` is set, because C++ does not allow them inside a namespace.

Include `host/dear_imgui.h`, never these files: it puts the library in the namespace `czimgui`.
The optional XenonLive overlay links a Dear ImGui of its own, of another version, and with the same
names in one program the linker would mix the two.
