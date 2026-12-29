// The in-game settings menu's layout. See settings_menu.h.
//
// Down the left side of the screen, with the game in view beside it: an orange bar for where the
// player is, a yellow tab for the open section, and boxes that lean like the lettering on the
// game's own menus. It comes out as marks (shapes and text) and places to click, computed together,
// so what looks like an arrow is where the arrow is. host/settings_menu_imgui.cpp paints it.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "menu_font.h"
#include "settings_menu.h"
#include "ui_font.h"
#include "ui_strings.h"

namespace SettingsMenu
{
namespace
{
using MenuFont::Face;

constexpr Ink kCream{ 239, 230, 214, 255 }, kQuiet{ 185, 169, 148, 255 }, kYellow{ 242, 179, 25, 255 },
    kOrange{ 232, 100, 27, 255 }, kDark{ 23, 16, 10, 255 }, kIdle{ 122, 111, 98, 255 },
    kRule{ 239, 230, 214, 28 }, kTrack{ 239, 230, 214, 46 }, kDarkTrack{ 23, 16, 10, 80 };
constexpr Ink Faded(Ink i) { i.a = 80; return i; }

constexpr float kLean = 0.2126f;     // tan 12 degrees: a slab's slant for its height
constexpr float kLeft0 = 64, kText0 = 84, kText1 = 684;   // the heading's and the rows' edges

struct Pen
{
    Picture& p;

    void Slab(float x, float y, float w, float h, Ink ink)
    {
        p.marks.push_back({ .kind = Mark::Slab, .x = x, .y = y, .w = w, .h = h, .ink = ink,
                            .slant = h * kLean });
    }
    void Sign(Mark::Kind kind, float x, float cy, float w, float h, Ink ink, float slant = 0)
    {
        p.marks.push_back({ .kind = kind, .x = x, .y = cy - h / 2, .w = w, .h = h, .ink = ink,
                            .slant = slant });
    }
    static Mark::Kind SignOf(char c)
    {
        return c == kUiCross[0] ? Mark::Cross : c == kUiCircle[0] ? Mark::Circle : Mark::Triangle;
    }
    static bool IsSign(char c) { return c >= 1 && c <= 3; }

    static float Width(const std::string& s, float size, Face face)
    {
        float w = 0;
        std::string run;
        for (const char c : s)
            if (IsSign(c))
                w += size * 0.8f;
            else
                run += c;
        return w + MenuFont::Width(face, size, run);
    }
    // Text from x, centred on cy, which must end by `right`. Returns where it ended. PlayStation's
    // button shapes are characters of the string (ui_font.h) and are drawn, not written.
    float Text(float x, float cy, const std::string& s, float size, Face face, Ink ink, float right)
    {
        if (x + Width(s, size, face) > right + 0.5f)
            p.overflow.push_back(s);
        std::string run;
        const auto flush = [&] {
            if (run.empty())
                return;
            if (!MenuFont::Has(face, run))
                p.overflow.push_back("no glyph in the font for: " + run);
            const float w = MenuFont::Width(face, size, run);
            p.marks.push_back({ .kind = Mark::Text, .x = x, .y = cy, .w = w, .ink = ink,
                                .size = size, .face = face, .text = run });
            x += w;
            run.clear();
        };
        for (const char c : s)
            if (IsSign(c))
            {
                flush();
                Sign(SignOf(c), x + size * 0.1f, cy, size * 0.6f, size * 0.6f, ink);
                x += size * 0.8f;
            }
            else
                run += c;
        flush();
        return x;
    }
    void Click(float x, float y, float w, float h, Action a)
    {
        p.targets.push_back({ a, int(x), int(y), int(std::ceil(w)), int(std::ceil(h)) });
    }

    // What a button is called, in the shape it has: a ring for a pad's face buttons, a keycap for
    // the rest. Returns where it ends.
    float Key(float x, float cy, uint32_t button, const Machine& m, Ink ink)
    {
        const bool pad = m.padPrompts;
        if (pad && (button == 0 || button == kA || button == kB || button == kY))
        {
            Sign(Mark::Ring, x, cy, 26, 26, ink);
            const std::string name = button ? PadButtonName(button, m.padLayout) : "";
            if (name.empty())
                Sign(Mark::Dpad, x + 6, cy, 14, 14, ink);
            else if (IsSign(name[0]))
                Sign(SignOf(name[0]), x + 7, cy, 12, 12, ink);
            else
                Text(x + 13 - Width(name, 18, MenuFont::Bold) / 2, cy, name, 18, MenuFont::Bold, ink,
                     x + 26);
            return x + 26;
        }
        const std::string name = pad ? PadButtonName(button, m.padLayout)
                                 : button == kA  ? UiText(UiStr::KeyEnter)
                                 : button == kB  ? UiText(UiStr::KeyEsc)
                                 : button == kY  ? "R"
                                 : button == kLB ? "Q"
                                 : button == kRB ? "E"
                                                 : UiText(UiStr::KeyArrows);
        const float text = Width(name, 18, MenuFont::Bold), w = std::max(28.0f, text + 16);
        Sign(Mark::Cap, x, cy, w, 27, ink);
        Text(x + (w - text) / 2, cy, name, 18, MenuFont::Bold, ink, x + w);
        return x + w;
    }
};

// The open section is yellow, and orange while the player is on the tabs: orange is always where
// the next press goes.
void Tabs(Pen& d, float cy, const Machine& m, const Cursor& c)
{
    static constexpr UiStr kNames[] = { UiStr::TabDisplay, UiStr::TabGraphics, UiStr::TabGame };
    const bool here = c.row == Cursor::kOnTabs;
    const auto key = [&](float x, uint32_t button) {
        const float end = d.Key(x, cy, button, m, kCream);
        d.Click(x - 6, cy - 20, end - x + 12, 40, { .button = button });
        return end;
    };
    float x = key(kLeft0, kLB) + 18;
    for (int i = 0; i < int(Tab::Count); ++i)
    {
        const std::string name = UiText(kNames[i]);
        const float w = Pen::Width(name, 25, MenuFont::Bold) + 48;
        const bool open = i == int(c.tab);
        if (open)
            d.Slab(x, cy - 20, w, 40, here ? kOrange : kYellow);
        d.Text(x + 24, cy, name, 25, MenuFont::Bold, open ? kDark : kQuiet, x + w);
        d.Click(x, cy - 20, w, 40, { .tab = i });
        x += w + 6;
    }
    key(x + 12, kRB);
}

// One row's control, which ends at the row's right edge. Returns where it begins.
float Control(Pen& d, int row, const View& v, float cy, float half, float size, bool on)
{
    constexpr float kArrowW = 10, kGap = 14;
    const Ink ink = v.idle ? kIdle : on ? kDark : kYellow, track = on ? kDarkTrack : kTrack;
    const float valueRight = kText1 - kArrowW - kGap;
    const float valueW = Pen::Width(v.value, size, MenuFont::Bold);
    float left = valueRight - valueW;
    d.Text(left, cy, v.value, size, MenuFont::Bold, ink, valueRight);
    if (v.kind == View::Switch)
    {
        constexpr float kW = 44, kH = 20, kKnob = 14;
        left = std::min(left, valueRight - 48) - kGap - kW;
        d.Slab(left, cy - kH / 2, kW, kH, v.on ? ink : track);
        d.Slab(v.on ? left + kW - kKnob - 3 : left + 3, cy - kH / 2 + 3, kKnob, kH - 6,
               !v.on ? (on ? kDark : kQuiet) : on ? kOrange : kDark);
        if (v.canRight)
            d.Click(left - 8, cy - half, kText1 - left + 8, half * 2, { .row = row, .button = kRight });
        return left;
    }
    if (v.kind == View::Bar)
    {
        constexpr float kBar = 147, kBetween = 3;
        const float step = (kBar + kBetween) / float(v.parts);
        left = std::min(left, valueRight - 56) - kGap - kBar;
        for (int i = 0; i < v.parts; ++i)
            d.Slab(left + float(i) * step, cy - 8, step - kBetween, 16, i < v.full ? ink : track);
    }
    if (!on)
        return left;
    // An end of the range keeps its arrow, faded, so the value stands still.
    if (v.canLeft || v.canRight)
    {
        d.Sign(Mark::Arrow, kText1 - kArrowW, cy, kArrowW, 17, v.canRight ? ink : Faded(ink), 1);
        left -= kGap + kArrowW;
        d.Sign(Mark::Arrow, left, cy, kArrowW, 17, v.canLeft ? ink : Faded(ink), -1);
    }
    if (v.canRight)
        d.Click(valueRight, cy - half, kText1 + 34 - valueRight, half * 2,
                { .row = row, .button = kRight });
    if (v.canLeft)
        d.Click(left - 12, cy - half, kArrowW + 24, half * 2, { .row = row, .button = kLeft });
    return left;
}

void RowsOf(Pen& d, float top, float room, const Machine& m, const Cursor& c)
{
    const auto rows = Rows(c.tab, m);
    const float pitch = std::floor(std::min(52.0f, room / float(rows.size())));
    const float size = pitch >= 48 ? 27 : 25;
    for (int i = 0; i < int(rows.size()); ++i)
    {
        const View v = Look(rows[size_t(i)], m, c);
        const float y = top + float(i) * pitch, cy = y + pitch / 2;
        const bool on = i == c.row;
        d.Click(kLeft0 - 14, y, kText1 - kLeft0 + 48, pitch, { .row = i });
        if (on)
            d.Slab(kLeft0 - 14, y, kText1 - kLeft0 + 48, pitch, kOrange);
        else if (i + 1 != c.row)
            d.p.marks.push_back({ .kind = Mark::Slab, .x = kLeft0, .y = y + pitch - 1,
                                  .w = kText1 - kLeft0 + 20, .h = 1, .ink = kRule });
        float right = v.value.empty() ? kText1 - 6 : Control(d, i, v, cy, pitch / 2, size, on);
        right -= 18;
        if (v.tag)
        {
            const float w = Pen::Width(v.tag, 20, MenuFont::SemiBold);
            right -= w;
            d.Text(right, cy, v.tag, 20, MenuFont::SemiBold, on ? kDark : kOrange, right + w);
            if (c.pendingW && rows[size_t(i)] == Row::Resolution)
                d.Click(right - 6, y, w + 12, pitch, { .row = i, .button = kX });
            right -= 14;
        }
        const Ink ink = v.idle && !on ? kIdle : on ? kDark : kCream;
        d.Text(kText0 + (v.sub ? 24 : 0), cy, v.label, size, MenuFont::SemiBold, ink, right);
    }
}

// The selected row's two lines, always in the same place, and the keys that work right now.
void Foot(Pen& d, float top, const Machine& m, const Cursor& c)
{
    const View v = Look(Selected(m, c), m, c);
    const auto sentence = [](const std::string& s) { return s.empty() ? s : s + "."; };
    const bool waiting = Selected(m, c) == Row::Resolution && c.pendingW;
    d.Text(kText0, top + 14, sentence(v.help), 25, MenuFont::SemiBold, waiting ? kYellow : kCream,
           kMenuRight);
    d.Text(kText0, top + 43, sentence(v.detail), 21, MenuFont::SemiBold, kQuiet, kMenuRight);
    float x = kText0;
    const float cy = top + 92;
    for (const Prompt& p : Prompts(m, c))
    {
        const float from = x;
        if (p.button == kRB)          // both ways round
            x = d.Key(x, cy, kLB, m, kCream) + 5;
        x = d.Key(x, cy, p.button, m, kCream) + 9;
        x = d.Text(x, cy, UiText(p.what), 21, MenuFont::SemiBold, kCream, kMenuRight);
        if (p.button)
            d.Click(from - 8, cy - 20, x - from + 16, 40, { .button = p.button });
        x += 26;
    }
}
} // namespace

Canvas CanvasFor(float screenW, float screenH)
{
    const float scale = std::max(0.01f, std::min(screenH / 720, screenW / 800));
    const auto whole = [&](float v) { return int(std::ceil(v / scale - 0.01f)); };
    return { scale, whole(screenW), whole(screenH) };
}

Picture DrawMenu(const Machine& m, const Cursor& c, int canvasW, int canvasH)
{
    Picture p;
    p.w = canvasW;
    p.h = canvasH;
    Pen d{ p };
    const float h = float(canvasH), end = float(std::max(canvasW, 901));
    const auto shade = [&](float from, float to, uint8_t a, uint8_t b) {
        p.marks.push_back({ .kind = Mark::Shade, .x = from, .y = 0, .w = to - from, .h = h,
                            .ink = { 18, 13, 10, a }, .ink2 = { 18, 13, 10, b } });
    };
    shade(0, 720, 247, 242);
    shade(720, 900, 242, 85);
    shade(900, end, 85, 34);

    const float y = (h - 720) / 2;    // a taller screen has the menu in its middle
    d.Text(kLeft0, y + 62, UiText(UiStr::PcSettings), 56, MenuFont::ExtraBold, kCream, kMenuRight);
    Tabs(d, y + 128, m, c);
    RowsOf(d, y + 168, 400, m, c);    // room for the longest tab, on a Mac
    Foot(d, y + 580, m, c);
    return p;
}
} // namespace SettingsMenu
