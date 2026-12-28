// CASE ZERO GUEST ADDRESSES. The title's named values, found and changed while it runs, for the
// live tuning panel. Only with CZ_LIVE_PANEL=1; without it each hook is one test of a flag.
//
// WHERE THEY COME FROM. An object that is described by a text file hands the parser a table of
// (name, type, address of its own field), one call of sub_82375518 each, and the parser
// (sub_823960A0) stores what the file says straight into the field. So that call names a live
// address. The types used here, from the parser's own switch: 1 = float, 2 = whole number, 4 = one
// byte, on or off. The rest (texts, vectors, hashes) are left out.
//
// WHEN AN ADDRESS STOPS BEING TRUE. The objects come and go with levels and items, and a write to
// one that is gone lands in whatever took its place. So every block the title's allocator hands
// out (sub_8277E778) is remembered, and freeing one (sub_82774CF8) drops the values inside it
// before the title gets to free it, under the same lock as our writes. A block handed out over a
// value drops it too, which covers a whole heap thrown away at once.
//
// That is not enough: some objects live in areas that the title empties and fills again on its own,
// and there "NumberOfZombies" read -1.08e9. So the object is remembered too. Its first word is its
// virtual table for as long as it lives, and a value whose object has another word there, or that
// is not a number of its kind, is dropped before it is shown or written.
//
// WHAT IT CANNOT KNOW. Whose a value is: the image has C++ type names for Havok only, so the ones of one name
// (one for each item, character, vehicle) are told apart by address only. And whether the title reads the
// field again. Many are read once, as the object
// is made, and changing those does nothing. `kTried` lists the ones seen to act at once.
#include "live_values.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

#include "live_guest.h"
#include "../kernel/memory.h"
#include "ppc_recomp_shared.h"

extern "C" PPC_FUNC(__imp__sub_82774CF8);   // free(block)

namespace
{
using LiveGuest::Value;

const char* const kTried[] = {
    "FOV",               // 60: the view widens
    "PoleLength_Base",   // 9: the camera pulls back while Chuck moves
};

struct Field
{
    std::string name;
    Value::Kind kind;
    uint32_t object = 0, table = 0;      // where its object is, and that object's first word
    bool changed = false;
    double before = 0;
};
std::mutex g_m;
std::map<uint32_t, uint32_t> g_blocks;   // start -> size
std::map<uint32_t, Field> g_fields;      // by address

bool On()
{
    static const bool on = [] {
        const char* e = getenv("CZ_LIVE_PANEL");
        return e && atoi(e) != 0;
    }();
    return on;
}

bool InImage(uint32_t a) { return a >= PPC_IMAGE_BASE && a < PPC_IMAGE_BASE + PPC_IMAGE_SIZE - 4; }

std::string Text(uint8_t* base, uint32_t at, size_t most)
{
    std::string s;
    for (; InImage(at) && s.size() < most; ++at)
    {
        const uint8_t c = PPC_LOAD_U8(at);
        if (c < 0x20 || c > 0x7E)
            break;
        s += char(c);
    }
    return s;
}

void DropWithin(uint32_t from, uint32_t size)
{
    g_fields.erase(g_fields.lower_bound(from), g_fields.lower_bound(from + size));
}

double Load(uint32_t at, Value::Kind kind)
{
    uint8_t* base = g_memory.base;
    if (kind == Value::Flag)
        return PPC_LOAD_U8(at);
    PPCRegister r;
    r.u32 = PPC_LOAD_U32(at);
    return kind == Value::Whole ? double(r.s32) : double(r.f32);
}

void Store(uint32_t at, Value::Kind kind, double v)
{
    uint8_t* base = g_memory.base;
    PPCRegister r;
    if (kind == Value::Flag)
    {
        PPC_STORE_U8(at, v != 0 ? 1 : 0);
        return;
    }
    if (kind == Value::Whole)
        r.s32 = int32_t(v);
    else
        r.f32 = float(v);
    PPC_STORE_U32(at, r.u32);
}

bool Alive(uint32_t at, const Field& f)
{
    uint8_t* base = g_memory.base;
    if (PPC_LOAD_U32(f.object) != f.table)
        return false;
    const double v = Load(at, f.kind);
    return f.kind == Value::Flag ? v <= 1 : std::isfinite(v) && std::fabs(v) < 1e8;
}

bool Holds(const std::string& text, const std::string& lower)
{
    return std::search(text.begin(), text.end(), lower.begin(), lower.end(), [](char a, char b) {
        return tolower(uint8_t(a)) == b;
    }) != text.end();
}

bool Tried(const std::string& name)
{
    return std::any_of(std::begin(kTried), std::end(kTried),
                       [&](const char* t) { return name == t; });
}
} // namespace

void LiveValues_Registered(uint8_t* base, uint32_t object, uint32_t name, uint32_t type,
                           uint32_t field)
{
    if (!On() || object < 0x10000 || (object & 3) || (type != 1 && type != 2 && type != 4) || field < 0x10000 ||
        (type != 4 && (field & 3)))
        return;
    Field f{ Text(base, name, 63),
             type == 1 ? Value::Decimal : type == 2 ? Value::Whole : Value::Flag,
             object, PPC_LOAD_U32(object) };
    if (f.name.empty() || !InImage(f.table))
        return;
    std::lock_guard<std::mutex> lock(g_m);
    // Inside a block we saw handed out, or in the image itself. Anything else (a stack) goes away
    // without a word.
    if (!InImage(field))
    {
        auto it = g_blocks.upper_bound(field);
        if (it == g_blocks.begin() || (--it, field - it->first >= it->second))
            return;
    }
    g_fields[field] = std::move(f);
}

void LiveValues_Allocated(uint32_t block, uint32_t size)
{
    if (!On() || !block)
        return;
    std::lock_guard<std::mutex> lock(g_m);
    DropWithin(block, size);
    g_blocks[block] = size;
}

PPC_FUNC(sub_82774CF8)
{
    if (On() && ctx.r3.u32)
    {
        std::lock_guard<std::mutex> lock(g_m);
        if (const auto it = g_blocks.find(ctx.r3.u32); it != g_blocks.end())
        {
            DropWithin(it->first, it->second);
            g_blocks.erase(it);
        }
    }
    __imp__sub_82774CF8(ctx, base);
}

std::vector<Value> LiveGuest::FindValues(const std::string& text)
{
    std::string lower = text;
    for (char& c : lower)
        c = char(tolower(uint8_t(c)));
    std::vector<Value> out;
    std::lock_guard<std::mutex> lock(g_m);
    for (auto it = g_fields.begin(); it != g_fields.end();)
    {
        const uint32_t at = it->first;
        const Field& f = it->second;
        if (!Alive(at, f))
        {
            it = g_fields.erase(it);
            continue;
        }
        ++it;
        const bool tried = Tried(f.name);
        if (lower.empty() ? !(f.changed || tried) : !Holds(f.name, lower))
            continue;
        out.push_back({ at, f.name, f.kind, Load(at, f.kind), tried, f.changed, f.before });
    }
    std::stable_sort(out.begin(), out.end(), [](const Value& a, const Value& b) {
        return a.tried != b.tried ? a.tried : a.name != b.name ? a.name < b.name : a.kind < b.kind;
    });
    return out;
}

bool LiveGuest::SetValue(uint32_t id, const std::string& name, double v)
{
    std::lock_guard<std::mutex> lock(g_m);
    const auto it = g_fields.find(id);
    if (it == g_fields.end() || it->second.name != name || !Alive(id, it->second) ||
        !std::isfinite(v) || std::fabs(v) >= 1e8)
        return false;
    Field& f = it->second;
    if (!f.changed)
        f.before = Load(id, f.kind);
    f.changed = v != f.before;
    Store(id, f.kind, v);
    return true;
}

// CZ_LIVE_VALUES=S:NAME=VALUE,...  at S seconds, set every live value of that name, or put
// it back with NAME=back; S:?TEXT logs
// the ones that match (one letter is the least there can be). How a value is tried without a hand on the mouse.
void LiveGuest::ValuesTick()
{
    static const auto start = std::chrono::steady_clock::now();
    static std::string left = [] {
        const char* e = getenv("CZ_LIVE_VALUES");
        return std::string(e ? e : "");
    }();
    while (!left.empty())
    {
        const double at = atof(left.c_str());
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < at)
            return;
        const std::string step = left.substr(0, left.find(','));
        left.erase(0, step.size() + 1);
        const size_t colon = step.find(':'), equals = step.find('=');
        if (colon == std::string::npos)
            continue;
        const bool list = step[colon + 1] == '?';
        const std::string name = list ? step.substr(colon + 2)
                                      : step.substr(colon + 1, equals - colon - 1);
        const bool back = equals != std::string::npos && step.substr(equals + 1) == "back";
        int set = 0;
        for (const Value& v : FindValues(name))
            if (list)
                fprintf(stderr, "[value] %08X %s = %g\n", v.id, v.name.c_str(), v.now);
            else if (v.name == name && equals != std::string::npos &&
                     (!back || v.changed) &&
                     SetValue(v.id, v.name, back ? v.before : atof(step.c_str() + equals + 1)) &&
                     !set++)
                fprintf(stderr, "[value] %.0f s: %s %g -> %s\n", at, v.name.c_str(), v.now, step.c_str() + equals + 1);
        if (!list && !set)
            fprintf(stderr, "[value] %.0f s: nothing live is called %s\n", at, name.c_str());
    }
}
