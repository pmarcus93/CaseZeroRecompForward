// THE PIPELINE CACHE STAMP'S CHECK (runtime/gpu/pipeline_cache_file.h).
//
// A damaged cache stops the game from starting, and the only code that stands in the way runs
// once, on a file a developer's machine never has. So every kind of bad file is made here. Give it
// a real cache as an argument to check that one as well. Exit 1 = a prediction failed.
#include "pipeline_cache_file.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

static int g_failed = 0;
static void Check(bool ok, const char* what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}
static bool Dropped(std::vector<char> f, const char* reason)
{
    const char* why = PipelineCacheFile::Take(f);
    return why && std::string(why).find(reason) != std::string::npos && f.empty();
}

int main(int argc, char** argv)
{
    using namespace PipelineCacheFile;
    std::vector<char> data(4099);           // not a multiple of 8: the last word is short
    for (size_t i = 0; i < data.size(); ++i)
        data[i] = char(i * 31 + (i >> 8));
    std::vector<char> good = data;
    Append(good);

    std::vector<char> f = good;
    Check(!Take(f) && f == data, "a stamped file gives back the same data");
    f.clear();
    Check(!Take(f) && f.empty(), "an empty file is a first start, not a fault");
    Check(Dropped(data, "older version"), "a file without a stamp is dropped");
    Check(Dropped(std::vector<char>(5, 'x'), "older version"), "a file shorter than a stamp is dropped");

    size_t missed = 0;
    for (size_t i = 0; i < data.size(); ++i)
    {
        std::vector<char> bad = good;
        bad[i] ^= 1;
        missed += !Dropped(bad, "damaged");
    }
    Check(missed == 0, "one changed bit in any byte of the data is found");

    std::vector<char> bad = good;
    bad.erase(bad.begin() + 100, bad.begin() + 108);
    Check(Dropped(bad, "damaged"), "missing data is found");
    bad = good;
    bad.resize(bad.size() - 1);
    Check(Dropped(bad, "older version"), "a file cut short is dropped");
    bad = good;
    bad[bad.size() - 8] ^= 2;
    Check(Dropped(bad, "different version"), "another stamp version is dropped");

    if (argc > 1)
    {
        std::ifstream in{ argv[1], std::ios::binary };
        std::vector<char> real{ std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
        const auto t0 = std::chrono::steady_clock::now();
        const size_t n = real.size();
        const char* why = Take(real);
        printf("      %s: %zu bytes, %s, %.1f ms\n", argv[1], n, why ? why : "good",
               std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    printf("%s (%d failed)\n", g_failed ? "FAIL" : "PASS", g_failed);
    return g_failed ? 1 : 0;
}
