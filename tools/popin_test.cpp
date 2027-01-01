// The pop-in detector's tracking (runtime/gpu/popin.h), on made-up scenes with known answers.
// Exit 1 = a prediction failed.
#include "popin.h"

#include <cstdio>
#include <functional>

using namespace Popin;

static int g_bad = 0;
static void Check(bool ok, const char* what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    g_bad += !ok;
}

static Sight Box(uint64_t mesh, float cx, float cy, float half, Place place = Place::Exact)
{
    Sight s;
    s.mesh = mesh;
    s.x0 = cx - half; s.x1 = cx + half;
    s.y0 = cy - half; s.y1 = cy + half;
    s.place = place;
    return s;
}

// Runs `frames` frames; `scene` says what is drawn in each. Mesh 1 is always there.
static std::vector<Event> Run(int frames, float inner, const std::function<void(int, Tracker&, Camera&)>& scene)
{
    Tracker t;
    std::vector<Event> out;
    for (int f = 1; f <= frames; ++f)
    {
        Camera c;
        c.known = true;
        c.forward[2] = 1;
        c.zoom = 1;
        t.See(Box(1, 0, -0.5f, 0.4f));
        scene(f, t, c);
        t.EndFrame(uint64_t(f), c, inner, out);
    }
    return out;
}

int main()
{
    auto e = Run(100, 1, [](int, Tracker& t, Camera&) { t.See(Box(2, 0.3f, 0, 0.1f)); });
    Check(e.empty(), "a still scene reports nothing");

    e = Run(100, 1, [](int f, Tracker& t, Camera&) { if (f >= 50) t.See(Box(2, 0.3f, 0, 0.1f)); });
    Check(e.size() == 1 && e[0].frame == 50 && e[0].cause == Cause::Middle, "one object appears in the middle");

    e = Run(100, 0.75f, [](int f, Tracker& t, Camera&) { if (f >= 50) t.See(Box(2, 0.85f, 0, 0.05f)); });
    Check(e.size() == 1 && e[0].cause == Cause::Side, "one appears beyond the 16:9 view");

    e = Run(100, 0.75f, [](int f, Tracker& t, Camera&) { if (f >= 50) t.See(Box(2, 0.3f, 0, 0.05f)); });
    Check(e.size() == 1 && e[0].cause == Cause::Middle, "on a wide screen the middle is still the middle");

    e = Run(100, 1, [](int f, Tracker& t, Camera&) {
        if (f >= 40) { Sight s = Box(2, 0.3f, 0, 0.1f); s.skipped = f < 46; t.See(s); } });
    Check(e.size() == 1 && e[0].frame == 46 && e[0].cause == Cause::Renderer && e[0].skippedFrames == 6,
          "one that we left out for six frames is ours");

    e = Run(100, 1, [](int f, Tracker& t, Camera&) { t.See(Box(f < 50 ? 2 : 3, 0.3f, 0, 0.1f)); });
    Check(e.size() == 1 && e[0].cause == Cause::Swap, "a detail level that changes is a swap");

    e = Run(100, 1, [](int f, Tracker& t, Camera& c) {
        if (f >= 50) { c.forward[2] = 0; c.forward[0] = 1; t.See(Box(2, 0.3f, 0, 0.1f)); } });
    Check(e.empty(), "a camera cut is a new baseline");

    e = Run(100, 1, [](int f, Tracker& t, Camera& c) {
        if (f >= 50) { c.forward[2] = 0; c.forward[0] = 1; }
        if (f >= 60) t.See(Box(2, 0.3f, 0, 0.1f)); });
    Check(e.size() == 1 && e[0].shotAge == 10, "late after a cut is reported, with the shot's age");

    e = Run(100, 1, [](int f, Tracker& t, Camera&) { if (f >= 50 && f < 55) t.See(Box(2, 0.3f, 0, 0.1f)); });
    Check(e.empty(), "a flash of five frames is not an object");

    e = Run(100, 1, [](int f, Tracker& t, Camera&) { if (f >= 50) t.See(Box(2, 1.08f - 0.002f * (f - 50), 0, 0.1f)); });
    Check(e.empty(), "one that comes in over the edge is not a pop");

    e = Run(100, 1, [](int f, Tracker& t, Camera&) {
        t.See(Box(2, -0.5f, 0, 0.1f)); if (f >= 50) t.See(Box(2, 0.5f, 0, 0.1f)); });
    Check(e.size() == 1 && e[0].sight.x0 > 0, "a second copy of a mesh that is there, and which one it is");

    e = Run(100, 1, [](int f, Tracker& t, Camera&) { if (f < 30 || f > 33) t.See(Box(2, 0.3f, 0, 0.1f)); });
    Check(e.empty(), "a gap of a few frames is not a new object");

    e = Run(100, 1, [](int f, Tracker& t, Camera&) { if (f >= 50) t.See(Box(2, 0, 0, 0, Place::None)); });
    Check(e.size() == 1 && e[0].area < 0, "one that cannot be placed is still reported");

    // Mesh 2 appears at frame 50, 10 m ahead. A volume around `x` turns near (or far) at `at`.
    const auto near2 = [](int at, float x, bool nowNear) {
        return Run(100, 1, [=](int f, Tracker& t, Camera&) {
            if (f == at)
            {
                Switch s;
                s.frame = uint64_t(f);
                s.nowNear = nowNear;
                s.centre[0] = x;
                s.centre[2] = 10;
                s.radius = 3;
                t.Note(s);
            }
            Sight s = Box(2, 0.3f, 0, 0.1f);
            s.world[2] = 10;
            if (f >= 50)
                t.See(s);
        });
    };
    e = near2(40, 0, true);
    Check(e.size() == 1 && e[0].cause == Cause::Distance && e[0].switchAge == 10 && e[0].distance == 10,
          "one that appears where the title has just switched the detail on");
    e = near2(40, 20, true);
    Check(e.size() == 1 && e[0].cause == Cause::Middle, "a switch somewhere else does not explain it");
    e = near2(40, 0, false);
    Check(e.size() == 1 && e[0].cause == Cause::Middle, "detail that was switched off does not explain it");

    printf(g_bad ? "%d FAILED\n" : "all passed\n", g_bad);
    return g_bad ? 1 : 0;
}
