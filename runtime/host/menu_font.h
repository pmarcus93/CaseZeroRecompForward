#pragma once
// THE IN-GAME MENU'S FONT: Barlow Condensed (thirdparty/barlow, SIL Open Font License), in three
// weights, inside the program (menu_font_data.cpp, which CMake makes from the .ttf files).
//
// Measured here with stb_truetype and drawn by Dear ImGui with its own copy of the same library,
// so host/settings_menu_panel.cpp can lay the menu out, and the mouse and the test can use that
// layout, without a Dear ImGui context or a window.
#include <cstddef>
#include <string>

namespace MenuFont
{
enum Face : int { SemiBold, Bold, ExtraBold, Faces };

struct File { const unsigned char* data; size_t size; };
File FileOf(Face face);

// Sizes are the em's, as in a design tool. Dear ImGui sizes a font from its highest to its lowest
// point instead, and this is how many times more that is.
float LineRatio(Face face);
float Width(Face face, float size, const std::string& utf8);
// Whether the font has every character. False means a box would be drawn for one.
bool Has(Face face, const std::string& utf8);
} // namespace MenuFont
