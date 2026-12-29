// See menu_font.h.
#include "menu_font.h"

#include <cstdint>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../thirdparty/imgui/imstb_truetype.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

// menu_font_data.cpp, made by CMake.
extern const unsigned char kBarlowSemiBold[], kBarlowBold[], kBarlowExtraBold[];
extern const size_t kBarlowSemiBoldSize, kBarlowBoldSize, kBarlowExtraBoldSize;

namespace MenuFont
{
namespace
{
struct Loaded
{
    stbtt_fontinfo info{};
    float perUnit = 0, ratio = 1;     // of the em
};
const Loaded& Of(Face face)
{
    static const struct All
    {
        Loaded face[Faces];
        All()
        {
            for (int i = 0; i < Faces; ++i)
            {
                Loaded& f = face[i];
                stbtt_InitFont(&f.info, FileOf(Face(i)).data, 0);
                int up = 0, down = 0, gap = 0;
                stbtt_GetFontVMetrics(&f.info, &up, &down, &gap);
                f.perUnit = stbtt_ScaleForMappingEmToPixels(&f.info, 1.0f);
                f.ratio = float(up - down) * f.perUnit;
            }
        }
    } all;
    return all.face[face];
}

// The next character of UTF-8 text, up to three bytes long; 0 at the end.
int Next(const char*& s)
{
    const auto byte = [&] { return *s ? uint8_t(*s++) : 0; };
    const int c = byte();
    if (c < 0xC0)
        return c;
    if (c < 0xE0)
        return (c & 0x1F) << 6 | (byte() & 0x3F);
    const int high = (c & 0x0F) << 12 | (byte() & 0x3F) << 6;
    return high | (byte() & 0x3F);
}
} // namespace

File FileOf(Face face)
{
    switch (face)
    {
        case Bold:      return { kBarlowBold, kBarlowBoldSize };
        case ExtraBold: return { kBarlowExtraBold, kBarlowExtraBoldSize };
        default:        return { kBarlowSemiBold, kBarlowSemiBoldSize };
    }
}

float LineRatio(Face face) { return Of(face).ratio; }

float Width(Face face, float size, const std::string& utf8)
{
    const Loaded& f = Of(face);
    int units = 0;                    // no kerning, because Dear ImGui does none
    for (const char* s = utf8.c_str(); const int c = Next(s);)
    {
        int advance = 0, bearing = 0;
        stbtt_GetCodepointHMetrics(&f.info, c, &advance, &bearing);
        units += advance;
    }
    return float(units) * f.perUnit * size;
}

bool Has(Face face, const std::string& utf8)
{
    for (const char* s = utf8.c_str(); const int c = Next(s);)
        if (!stbtt_FindGlyphIndex(&Of(face).info, c))
            return false;
    return true;
}
} // namespace MenuFont
