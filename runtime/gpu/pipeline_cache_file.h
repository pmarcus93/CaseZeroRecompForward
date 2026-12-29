#pragma once
// The stamp at the end of the saved pipeline cache.
//
// The drivers check only the header of the data they are given. Text damaged further in goes
// straight to the shader compiler, and on a Mac that ends the process at every start
// (docs/guard-pool-claims.md).
//
// THE STAMP SAYS TWO THINGS, and the checksum is the lesser one. A stray write from our own
// workers damaged the cache in memory, BEFORE it was saved, so a checksum taken at the save
// would have vouched for the damage. What protects a player is that builds with that fault wrote
// no stamp: a file without one is dropped once and built again. If such a fault is ever found
// again, raise kVersion in the release that fixes it.
//
// At the end, not the start, so the data stays where an older build or a tool expects it.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace PipelineCacheFile
{
constexpr uint32_t kMagic = 0x4350435A;   // "ZCPC"
constexpr uint32_t kVersion = 1;

struct Stamp
{
    uint64_t bytes = 0;      // of the driver's data, which is everything before the stamp
    uint64_t sum = 0;
    uint32_t version = kVersion;
    uint32_t magic = kMagic;
};
static_assert(sizeof(Stamp) == 24);

// Eight bytes a step, because a cache can be tens of MB and this runs at every start. Each step
// is reversible, so changing any one word always changes the result.
inline uint64_t Sum(const char* p, size_t n)
{
    uint64_t h = 1469598103934665603ull ^ n;
    for (; n; )
    {
        uint64_t w = 0;
        const size_t k = n < 8 ? n : 8;
        memcpy(&w, p, k);
        h = (h ^ w) * 1099511628211ull;
        h ^= h >> 32;
        p += k;
        n -= k;
    }
    return h;
}

inline void Append(std::vector<char>& data)
{
    Stamp s;
    s.bytes = data.size();
    s.sum = Sum(data.data(), data.size());
    const char* p = reinterpret_cast<const char*>(&s);
    data.insert(data.end(), p, p + sizeof s);
}

// Leaves the driver's data in `file` and returns null, or empties it and says why. An empty file
// is not a fault: it is a first start.
inline const char* Take(std::vector<char>& file)
{
    if (file.empty())
        return nullptr;
    const char* why = nullptr;
    Stamp s;
    s.magic = 0;
    if (file.size() > sizeof s)
        memcpy(&s, file.data() + file.size() - sizeof s, sizeof s);
    const size_t n = file.size() - (file.size() > sizeof s ? sizeof s : 0);
    if (s.magic != kMagic)
        why = "saved by an older version, which could damage it";
    else if (s.version != kVersion)
        why = "saved by a different version";
    else if (s.bytes != n || s.sum != Sum(file.data(), n))
        why = "damaged";
    file.resize(why ? 0 : n);
    return why;
}
} // namespace PipelineCacheFile
