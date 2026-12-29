#pragma once
// THE IN-GAME SETTINGS MENU ON THE SCREEN: paints what host/settings_menu_panel.cpp laid out, with
// Dear ImGui (gpu/imgui_layer.h). The thread that draws calls both.
namespace MenuPanel
{
// Once, after the context is made.
void AddFonts();
// Between NewFrame and Render, while the menu is open. Returns how far right it reaches, in pixels.
float Build();
} // namespace MenuPanel
