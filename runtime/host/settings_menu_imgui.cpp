// See settings_menu_imgui.h.
#include "settings_menu_imgui.h"

#include <algorithm>

#include "dear_imgui.h"
#include "menu_font.h"
#include "settings_menu.h"
#include "window.h"

namespace MenuPanel
{
namespace
{
using namespace czimgui;
using SettingsMenu::Mark;

ImFont* g_fonts[MenuFont::Faces];

ImU32 InkOf(const SettingsMenu::Ink& i) { return IM_COL32(i.r, i.g, i.b, i.a); }

void Paint(ImDrawList* d, const Mark& m, float s)
{
    const ImVec2 a(m.x * s, m.y * s), size(m.w * s, m.h * s), b = a + size, mid = a + size * 0.5f;
    const ImU32 ink = InkOf(m.ink);
    const float line = std::max(1.0f, 2 * s);
    switch (m.kind)
    {
        case Mark::Slab:
        {
            const float lean = m.slant * s / 2;
            const ImVec2 at[] = { { a.x + lean, a.y }, { b.x + lean, a.y }, { b.x - lean, b.y },
                                  { a.x - lean, b.y } };
            if (m.slant == 0)
                d->AddRectFilled(a, { b.x, a.y + std::max(1.0f, size.y) }, ink);
            else
                d->AddConvexPolyFilled(at, 4, ink);
            break;
        }
        case Mark::Shade:
            d->AddRectFilledMultiColor(a, b, ink, InkOf(m.ink2), InkOf(m.ink2), ink);
            break;
        case Mark::Text:
        {
            const float tall = m.size * s * MenuFont::LineRatio(MenuFont::Face(m.face));
            d->AddText(g_fonts[m.face], tall, { a.x, a.y - tall / 2 }, ink, m.text.c_str());
            break;
        }
        case Mark::Cap:
            d->AddRect(a, b, ink, 5 * s, line);
            break;
        case Mark::Ring:
        case Mark::Circle:
            d->AddCircle(mid, size.x / 2 - line / 2, ink, 0, line);
            break;
        case Mark::Arrow:
        {
            const float tip = m.slant < 0 ? a.x : b.x, back = m.slant < 0 ? b.x : a.x;
            const ImVec2 at[] = { { back, a.y }, { tip, mid.y }, { back, b.y } };
            d->AddPolyline(at, 3, ink, 3 * s);
            break;
        }
        case Mark::Cross:
            d->AddLine(a, b, ink, line);
            d->AddLine({ b.x, a.y }, { a.x, b.y }, ink, line);
            break;
        case Mark::Triangle:
            d->AddTriangle({ mid.x, a.y }, { b.x, b.y - size.y * 0.1f }, { a.x, b.y - size.y * 0.1f },
                           ink, line);
            break;
        case Mark::Dpad:
        {
            const ImVec2 arm = size * 0.17f;
            d->AddRectFilled({ mid.x - arm.x, a.y }, { mid.x + arm.x, b.y }, ink);
            d->AddRectFilled({ a.x, mid.y - arm.y }, { mid.x - arm.x, mid.y + arm.y }, ink);
            d->AddRectFilled({ mid.x + arm.x, mid.y - arm.y }, { b.x, mid.y + arm.y }, ink);
            break;
        }
    }
}
} // namespace

void AddFonts()
{
    for (int i = 0; i < MenuFont::Faces; ++i)
    {
        const MenuFont::File file = MenuFont::FileOf(MenuFont::Face(i));
        ImFontConfig config;
        config.FontDataOwnedByAtlas = false;      // it is part of the program
        g_fonts[i] = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
            const_cast<unsigned char*>(file.data), int(file.size), 0.0f, &config);
    }
}

float Build()
{
    using namespace SettingsMenu;
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    const Canvas canvas = CanvasFor(screen.x, screen.y);
    const Picture p = DrawMenu(Host_PanelMachine(), PanelCursor(), canvas.w, canvas.h);
    // Behind the performance panel, whose rows are in this menu.
    ImDrawList* d = ImGui::GetBackgroundDrawList();
    for (const Mark& m : p.marks)
        Paint(d, m, canvas.scale);
    return float(kMenuRight) * canvas.scale;
}
} // namespace MenuPanel
