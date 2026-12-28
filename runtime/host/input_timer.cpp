// The input delay timer. See input_timer.h for what it measures and how.
#include "input_timer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>

namespace InputTimer
{
std::atomic<bool> g_on{ false };

namespace
{
uint64_t Now()
{
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
}

// What counts as one input. A stick direction and a trigger count when they cross into
// clearly-held, and again only after they have been let go: a resting stick that drifts, or a
// push that wobbles at the threshold, must not make a stream of presses.
enum : uint32_t
{
    kLT = 1u << 16, kRT = 1u << 17,
    kLSLeft = 1u << 18, kLSRight = 1u << 19, kLSDown = 1u << 20, kLSUp = 1u << 21,
    kRSLeft = 1u << 22, kRSRight = 1u << 23, kRSDown = 1u << 24, kRSUp = 1u << 25,
};
constexpr uint32_t kCamera = kRSLeft | kRSRight | kRSDown | kRSUp;
constexpr int kStickIn = 12000, kStickOut = 8000, kTriggerIn = 60, kTriggerOut = 30;

struct Name { uint32_t bit; const char* name; };
constexpr Name kNames[] = {
    { 0, "NONE" },   // CZ_INPUT_TIMER_PRESS=NONE:S: press nothing, give the pad back at S seconds
    { 0x0001, "UP" }, { 0x0002, "DOWN" }, { 0x0004, "LEFT" }, { 0x0008, "RIGHT" },
    { 0x0010, "START" }, { 0x0020, "BACK" }, { 0x0040, "L3" }, { 0x0080, "R3" },
    { 0x0100, "LB" }, { 0x0200, "RB" }, { 0x1000, "A" }, { 0x2000, "B" }, { 0x4000, "X" },
    { 0x8000, "Y" }, { kLT, "LT" }, { kRT, "RT" }, { kLSLeft, "LSLEFT" },
    { kLSRight, "LSRIGHT" }, { kLSDown, "LSDOWN" }, { kLSUp, "LSUP" }, { kRSLeft, "RSLEFT" },
    { kRSRight, "RSRIGHT" }, { kRSDown, "RSDOWN" }, { kRSUp, "RSUP" },
};
const char* NameOf(uint32_t bit)
{
    for (const Name& n : kNames)
        if (n.bit == bit)
            return n.name;
    return "?";
}

uint32_t Held(const Pad& p, uint32_t before)
{
    uint32_t m = p.buttons;
    auto side = [&](int value, uint32_t bit, int in, int out) {
        if (value >= ((before & bit) ? out : in))
            m |= bit;
    };
    side(p.lt, kLT, kTriggerIn, kTriggerOut);
    side(p.rt, kRT, kTriggerIn, kTriggerOut);
    side(-int(p.lx), kLSLeft, kStickIn, kStickOut);
    side(p.lx, kLSRight, kStickIn, kStickOut);
    side(-int(p.ly), kLSDown, kStickIn, kStickOut);
    side(p.ly, kLSUp, kStickIn, kStickOut);
    side(-int(p.rx), kRSLeft, kStickIn, kStickOut);
    side(p.rx, kRSRight, kStickIn, kStickOut);
    side(-int(p.ry), kRSDown, kStickIn, kStickOut);
    side(p.ry, kRSUp, kStickIn, kStickOut);
    return m;
}

struct Press
{
    uint32_t number = 0, bit = 0;
    bool synthetic = false;
    int group = kNoGroup;
    bool published = false;
    uint32_t packet = 0, frame = 0;
    int samples = 0;             // how many the title took out of its queue with this one
    double lookGapMs = 0;        // since the host looked before: how old the press may be
    uint64_t presentId = 0;
    // steady_clock ns, 0 = not reached
    uint64_t seen = 0, read = 0, took = 0, handed = 0, drawing = 0, swap = 0, submit = 0,
             shown = 0;
};

struct Done
{
    int group;
    double ms[kSteps];           // < 0 = N/A
};

std::mutex g_m;                  // presses come at human speed: one lock for everything
std::deque<Press> g_open;
std::deque<Done> g_done;
constexpr size_t kKeep = 400;
uint32_t g_number = 0, g_missed = 0;
uint32_t g_times = 0, g_refused = 0;   // display times reported, and not believed
int g_group = kNoGroup;
uint32_t g_hostHeld = 0, g_fakeHeld = 0;

// HOW OLD THE NEWEST READING IS when the title takes its input: every frame, not only those
// with a press, so it is known long before enough presses are in.
uint64_t g_lastRead = 0;
std::vector<float> g_age;

// When each frame of the title passed the steps between b and c.
struct FrameTimes { uint32_t frame; uint64_t handed, drawing, swap; };
FrameTimes g_frames[64];
uint32_t g_drawing = 0, g_reached = 0;

// The last present calls, on the feedback's clock.
struct Call { uint64_t before, after; };
Call g_calls[64];
uint32_t g_callAt = 0;

std::atomic<uint64_t> g_lastLoop{ 0 };
double g_loopGapMs = 0;          // window thread only

// THE CAMERA CHECK, the one part of the title's own reaction that shows in the draw stream:
// after a push of the right stick, which submitted frame is the first with another camera? It
// is independent of every tag above, so it also checks them: a camera that moves BEFORE the
// tagged frame would mean the tag is wrong. Judged only when the camera had been still.
//
// The numbers come from one draw, and now and then a frame begins with a different one: a
// jump that large is not a camera turning, and that frame is left out.
float g_camera[12] = {};
bool g_cameraJumped = false;
constexpr double kMoved = 3e-4, kJump = 0.05;   // of the numbers' own size
constexpr uint32_t kStillFrames = 5;
double CameraChange(const float now[12])
{
    double size = 0, change = 0;
    for (int i = 0; i < 12; ++i)
    {
        size += double(g_camera[i]) * g_camera[i];
        change += (double(now[i]) - g_camera[i]) * (double(now[i]) - g_camera[i]);
    }
    return size > 0 ? std::sqrt(change / size) : 1.0;
}
uint32_t g_still = 0;
struct Watch { uint32_t number, bit, frame; uint64_t since; int frames; bool active; };
Watch g_watch{};

int g_testRead = 0, g_testSubmit = 0, g_testShow = 0;
bool g_showDelayDue = false;     // renderer thread

double Ms(uint64_t from, uint64_t to)
{
    return from && to ? double(int64_t(to - from)) / 1e6 : -1.0;
}
std::string Text(double ms)
{
    char b[24];
    if (ms < 0)
        return "N/A";
    snprintf(b, sizeof b, "%.1f", ms);
    return b;
}

Stat StatOf(int group, int step)
{
    Stat s;
    std::vector<double> v;
    s.last = -1;
    for (const Done& d : g_done)
        if (group == kAll || d.group == group)
        {
            s.last = d.ms[step];
            if (d.ms[step] >= 0)
                v.push_back(d.ms[step]);
        }
    s.n = int(v.size());
    if (v.empty())
        return s;
    std::sort(v.begin(), v.end());
    s.median = v.size() % 2 ? v[v.size() / 2] : (v[v.size() / 2 - 1] + v[v.size() / 2]) / 2;
    s.worst = v.back();
    return s;
}

void LogSummary()
{
    static const char* const kStepName[kSteps] = { "a-b", "b-c", "c-d", "total" };
    std::string line;
    for (int i = 0; i < kSteps; ++i)
    {
        const Stat s = StatOf(kAll, i);
        char b[96];
        if (s.n)
            snprintf(b, sizeof b, " | %s median %.1f worst %.1f (n=%d)", kStepName[i], s.median,
                     s.worst, s.n);
        else
            snprintf(b, sizeof b, " | %s N/A", kStepName[i]);
        line += b;
    }
    fprintf(stderr, "[input-timer] last %zu presses, ms%s | %u never read by the game\n",
            g_done.size(), line.c_str(), g_missed);
    if (!g_age.empty())
    {
        std::sort(g_age.begin(), g_age.end());
        fprintf(stderr, "[input-timer] newest reading when the title took its input: median %.2f, "
                        "p95 %.2f, worst %.2f ms old (%zu frames)\n", g_age[g_age.size() / 2],
                g_age[g_age.size() * 95 / 100], g_age.back(), g_age.size());
        g_age.clear();
    }
    if (g_times && g_refused * 10 > g_times)
        fprintf(stderr, "[input-timer] %u of %u display times were not real and count as N/A: "
                        "macOS gives none for a window that is covered or minimised\n",
                g_refused, g_times);
    g_times = g_refused = 0;
}

void Finish(const Press& p)
{
    Done d{ p.group == g_group ? p.group : kNoGroup, {} };
    d.ms[kHostToGame] = Ms(p.seen, p.read);
    d.ms[kGameToSubmit] = Ms(p.read, p.submit);
    d.ms[kSubmitToDisplay] = Ms(p.submit, p.shown);
    d.ms[kTotal] = Ms(p.seen, p.shown);
    g_done.push_back(d);
    if (g_done.size() > kKeep)
        g_done.pop_front();
    // The parts of b to c, because that is where a frame has the most places to wait:
    // the title's input queue, the rest of its frame, the wait for its draw thread, drawing
    // (recording the frame), and the pump and the renderer up to the submit.
    fprintf(stderr,
            "[input-timer] #%u %s%s a-b %s, b-c %s, c-d %s, total %s ms | b-c: taken %s, frame "
            "%s, draw starts %s, swap written %s, submitted %s | title frame %u, %d queued "
            "samples, host looked %.1f ms before\n",
            p.number, NameOf(p.bit), p.synthetic ? " (synthetic, no step a)" : "",
            Text(d.ms[0]).c_str(), Text(d.ms[1]).c_str(), Text(d.ms[2]).c_str(),
            Text(d.ms[3]).c_str(), Text(Ms(p.read, p.took)).c_str(),
            Text(Ms(p.took, p.handed)).c_str(), Text(Ms(p.handed, p.drawing)).c_str(),
            Text(Ms(p.drawing, p.swap)).c_str(), Text(Ms(p.swap, p.submit)).c_str(), p.frame,
            p.samples, p.lookGapMs);
    if (g_done.size() % 10 == 0 || g_done.size() == kKeep)
        LogSummary();
}

void Open(uint32_t bit, bool synthetic, uint64_t seen, uint64_t read, uint32_t packet)
{
    Press p;
    p.number = ++g_number;
    p.bit = bit;
    p.synthetic = synthetic;
    p.group = g_group;
    p.seen = seen;
    p.read = read;
    p.published = synthetic;
    p.packet = packet;
    p.lookGapMs = synthetic ? 0 : g_loopGapMs;
    g_open.push_back(p);
    if (g_open.size() > 64)      // a screen that never presents, or a port without the hooks
        g_open.pop_front();
    if ((bit & kCamera) && g_still >= kStillFrames)
        g_watch = { p.number, bit, 0, seen ? seen : read, 0, true };
}

FrameTimes& Times(uint32_t frame)
{
    FrameTimes& f = g_frames[frame % 64];
    if (f.frame != frame)
        f = { frame, 0, 0, 0 };
    return f;
}

struct RobotPlan
{
    bool on = false;
    uint32_t bit = 0;
    uint64_t startNs = 0, everyNs = 0;
} g_robot;
std::atomic<bool> g_robotRunning{ false };
} // namespace

void Init()
{
    if (const char* e = getenv("CZ_INPUT_TIMER_TEST"))
    {
        char step[16];
        int ms = 0;
        for (const char* at = e; at && *at; at = strchr(at, ','), at = at ? at + 1 : at)
            if (sscanf(at, "%15[a-z]:%d", step, &ms) == 2 && ms > 0)
                (!strcmp(step, "read") ? g_testRead
                 : !strcmp(step, "submit") ? g_testSubmit : g_testShow) = ms;
        fprintf(stderr, "[input-timer] CZ_INPUT_TIMER_TEST: delay ADDED on purpose, ms: "
                        "read %d, submit %d, show %d\n", g_testRead, g_testSubmit, g_testShow);
    }
    if (const char* e = getenv("CZ_INPUT_TIMER_PRESS"))
    {
        char name[16] = "";
        int start = 20, every = 1500;
        if (sscanf(e, "%15[A-Z0-9]:%d:%d", name, &start, &every) >= 1)
            for (const Name& n : kNames)
                if (!strcmp(n.name, name))
                    g_robot = { true, n.bit, uint64_t(start) * 1'000'000'000ull,
                                uint64_t(std::max(every, 400)) * 1'000'000ull };
        if (g_robot.on && !g_robot.bit)
            fprintf(stderr, "[input-timer] CZ_INPUT_TIMER_PRESS: the real controller takes over "
                            "from the synthetic sequence at %d s\n", start);
        else if (g_robot.on)
            fprintf(stderr, "[input-timer] CZ_INPUT_TIMER_PRESS: pressing %s about every %d ms "
                            "from %d s. Not a person's input.\n", name, every, start);
        else
            fprintf(stderr, "[input-timer] CZ_INPUT_TIMER_PRESS=%s: no such input\n", e);
    }
    const char* on = getenv("CZ_INPUT_TIMER");
    if ((on && strcmp(on, "0")) || g_robot.on || g_testRead || g_testSubmit || g_testShow)
        SetOn(true);
}

void SetOn(bool on)
{
    std::lock_guard<std::mutex> lock(g_m);
    if (on == On())
        return;
    g_open.clear();
    g_watch.active = false;
    g_still = 0;
    g_hostHeld = g_fakeHeld = ~0u;   // what is down already is not a press
    g_lastLoop.store(0, std::memory_order_relaxed);
    g_on.store(on, std::memory_order_relaxed);
    fprintf(stderr, "[input-timer] %s\n",
            on ? "ON. a: host sees it, b: game reads it, c: its frame is submitted, d: that "
                 "frame is on the display"
               : "off");
}

void HostLoop()
{
    if (!On())
        return;
    const uint64_t now = Now();
    const uint64_t last = g_lastLoop.exchange(now, std::memory_order_relaxed);
    g_loopGapMs = last ? double(now - last) / 1e6 : 0;
}

void HostSample(const Pad& pad)
{
    if (!On())
        return;
    const uint64_t now = Now();
    std::lock_guard<std::mutex> lock(g_m);
    const uint32_t held = Held(pad, g_hostHeld);
    const uint32_t pressed = held & ~g_hostHeld;
    g_hostHeld = held;
    for (uint32_t bit = 1; pressed && bit <= kRSUp; bit <<= 1)
        if (pressed & bit)
            Open(bit, false, now, 0, 0);
}

void HostPublished(uint32_t packet, const Pad& pad)
{
    if (!On())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    for (Press& p : g_open)
        if (!p.published && (Held(pad, p.bit) & p.bit))
        {
            p.published = true;
            p.packet = packet;
        }
}

void GameRead(uint32_t packet, const Pad& pad, bool synthetic)
{
    if (!On())
        return;
    const uint64_t now = Now();
    std::lock_guard<std::mutex> lock(g_m);
    g_lastRead = now;
    if (synthetic)
    {
        // The sequence is what the game hears, so a real press made meanwhile never reaches
        // it. Kept, it would be "read" when the sequence ends, a minute late.
        std::erase_if(g_open, [](const Press& p) { return !p.synthetic && !p.read; });
        const uint32_t held = Held(pad, g_fakeHeld);
        const uint32_t pressed = held & ~g_fakeHeld;
        g_fakeHeld = held;
        for (uint32_t bit = 1; pressed && bit <= kRSUp; bit <<= 1)
            if (pressed & bit)
                Open(bit, true, 0, now, packet);
        return;
    }
    for (size_t i = 0; i < g_open.size();)
    {
        Press& p = g_open[i];
        if (!p.synthetic && p.published && !p.read && packet >= p.packet)
        {
            // Pressed and let go between two reads: the game never saw it. That is lost
            // input, not slow input, and it is counted apart.
            if (!(Held(pad, p.bit) & p.bit))
            {
                ++g_missed;
                fprintf(stderr, "[input-timer] #%u %s was released before the game read it\n",
                        p.number, NameOf(p.bit));
                g_open.erase(g_open.begin() + long(i));
                continue;
            }
            p.read = now;
            // The packet the title holds is the one it read, which may be a later one.
            p.packet = packet;
        }
        ++i;
    }
}

void GameTook(uint32_t newestPacket, int samples)
{
    if (!On())
        return;
    const uint64_t now = Now();
    std::lock_guard<std::mutex> lock(g_m);
    if (g_lastRead && g_age.size() < 20000)
        g_age.push_back(float(Ms(g_lastRead, now)));
    for (Press& p : g_open)
        if (p.read && !p.took && p.packet <= newestPacket)
        {
            p.took = now;
            p.samples = samples;
        }
}

void FrameHandedOff(uint32_t frame)
{
    if (!On())
        return;
    const uint64_t now = Now();
    std::lock_guard<std::mutex> lock(g_m);
    Times(frame).handed = now;
    for (Press& p : g_open)
        if (p.took && !p.frame)
        {
            p.frame = frame;
            p.handed = now;
            if (g_watch.active && g_watch.number == p.number)
                g_watch.frame = frame;
        }
}

void FrameDrawing(uint32_t frame)
{
    if (!On())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    g_drawing = frame;
    Times(frame).drawing = Now();
}

uint32_t SwapTag()
{
    if (!On())
        return 0;
    std::lock_guard<std::mutex> lock(g_m);
    if (g_drawing)
        Times(g_drawing).swap = Now();
    return g_drawing;
}

void SwapReached(uint32_t tag)
{
    if (On())
        g_reached = tag;         // written and read by the renderer thread
}

void Submitted(const float camera[12])
{
    if (!On() || !g_reached)
        return;
    const uint64_t now = Now();
    std::lock_guard<std::mutex> lock(g_m);
    for (Press& p : g_open)
        if (p.frame && !p.submit && p.frame <= g_reached)
        {
            const FrameTimes& f = Times(p.frame);
            p.drawing = f.drawing;
            p.swap = f.swap;
            p.submit = now;
            g_showDelayDue = true;
        }
    // Without a window nothing is ever displayed, so the submit is the last step there is.
    static const bool headless = getenv("CZ_NO_WINDOW") != nullptr;
    if (headless)
        std::erase_if(g_open, [](const Press& p) { return p.submit ? (Finish(p), true) : false; });
    const double change = CameraChange(camera);
    const bool jumped = !(change < kJump);
    const bool moved = !jumped && change > kMoved;
    if (!jumped || g_cameraJumped)       // twice running: the scene changed, start from here
        memcpy(g_camera, camera, sizeof g_camera);
    g_cameraJumped = jumped && !g_cameraJumped;
    if (g_watch.active)
    {
        ++g_watch.frames;
        if (moved)
        {
            const double ms = Ms(g_watch.since, now);
            if (!g_watch.frame)
                fprintf(stderr, "[input-timer] #%u camera moved after %.1f ms, BEFORE the frame "
                                "with the press: it was not still, or the frame tag is wrong\n",
                        g_watch.number, ms);
            else
                fprintf(stderr, "[input-timer] #%u camera first moved in title frame %u, %+d "
                                "after the frame with the press; submitted %.1f ms after the "
                                "press\n", g_watch.number, g_reached,
                        int(g_reached) - int(g_watch.frame), ms);
            g_watch.active = false;
        }
        else if (Ms(g_watch.since, now) > 3000)
        {
            fprintf(stderr, "[input-timer] #%u the camera did not move within 3 s\n",
                    g_watch.number);
            g_watch.active = false;
        }
    }
    if (!jumped)
        g_still = moved ? 0 : g_still + 1;
}

void Presented(uint64_t id, uint64_t beforeNs, uint64_t afterNs)
{
    if (!On())
        return;
    std::lock_guard<std::mutex> lock(g_m);
    g_calls[g_callAt++ % 64] = { beforeNs, afterNs };
    for (size_t i = 0; i < g_open.size();)
    {
        Press& p = g_open[i];
        if (p.submit && !p.presentId)
            p.presentId = id;
        // No feedback on this machine, or none came for this frame: d is N/A.
        if (p.submit && (!id || p.presentId + 24 < id))
        {
            Finish(p);
            g_open.erase(g_open.begin() + long(i));
            continue;
        }
        ++i;
    }
}

void Displayed(uint64_t id, uint64_t shownNs, uint64_t nowNs)
{
    if (!On() || !shownNs || !id)
        return;
    std::lock_guard<std::mutex> lock(g_m);
    // MOLTENVK REPORTS A TIME EVEN WHEN METAL GAVE IT NONE: the moment its own callback ran,
    // which happens inside our next present call or just before it. Such a value would read
    // as a plausible display time, so one that lands on a present call is refused. A true
    // one lands there by chance about once in a hundred, and is then lost, not wrong.
    ++g_times;
    for (const Call& c : g_calls)
        if (c.after && shownNs + 200'000 >= c.before && shownNs <= c.after + 200'000)
        {
            ++g_refused;
            return;
        }
    // The two clocks may differ by how long the machine has slept: carry the age over.
    const uint64_t steady = Now();
    const uint64_t shown = steady - (nowNs > shownNs ? nowNs - shownNs : 0);
    for (size_t i = 0; i < g_open.size();)
    {
        Press& p = g_open[i];
        if (p.submit && p.presentId == id)
        {
            p.shown = shown;
            Finish(p);
            g_open.erase(g_open.begin() + long(i));
            continue;
        }
        ++i;
    }
}

void SetGroup(int group)
{
    std::lock_guard<std::mutex> lock(g_m);
    g_group = group;
}

void ClearGroup(int group)
{
    std::lock_guard<std::mutex> lock(g_m);
    if (group == kAll)
        g_done.clear();
    for (Done& d : g_done)
        if (d.group == group)
            d.group = kNoGroup;
}

void Read(int group, Stat out[kSteps])
{
    std::lock_guard<std::mutex> lock(g_m);
    for (int i = 0; i < kSteps; ++i)
        out[i] = StatOf(group, i);
}

std::vector<std::string> Table(int group)
{
    static const char* const kLabel[kSteps] = { "HOST TO GAME", "GAME TO SUBMIT",
                                                "SUBMIT TO SCREEN", "TOTAL" };
    Stat s[kSteps];
    Read(group, s);
    std::vector<std::string> lines;
    for (int i = 0; i < kSteps; ++i)
    {
        char b[96];
        const std::string median = s[i].n ? Text(s[i].median) : "N/A";
        const std::string worst = s[i].n ? Text(s[i].worst) : "N/A";
        snprintf(b, sizeof b, "%-17s%7s%7s%7s", kLabel[i], Text(s[i].last).c_str(),
                 median.c_str(), worst.c_str());
        lines.push_back(b);
    }
    return lines;
}

int TestReadMs() { return g_testRead; }
int TestSubmitMs() { return g_testSubmit; }
void TestShowDelay()
{
    if (g_testShow && g_showDelayDue)
        std::this_thread::sleep_for(std::chrono::milliseconds(g_testShow));
    g_showDelayDue = false;
}

bool RobotRunning() { return g_robotRunning.load(std::memory_order_relaxed); }

bool Robot(Pad& pad)
{
    if (!g_robot.on)
        return false;
    static const uint64_t origin = Now();
    static uint64_t next = 0, release = 0;
    static uint32_t dice = 0x9E3779B9;
    const uint64_t now = Now();
    if (now - origin < g_robot.startNs)
        return false;
    g_robotRunning.store(true, std::memory_order_relaxed);
    if (!next)
        next = now;
    if (now >= next)
    {
        // A little irregular on purpose: a period that divides the frame would press at the
        // same point of every frame and measure that point only.
        dice ^= dice << 13, dice ^= dice >> 17, dice ^= dice << 5;
        release = now + 200'000'000ull;
        next = now + g_robot.everyNs + uint64_t(dice % 100) * 1'000'000ull;
    }
    if (now >= release)
        return true;
    const uint32_t b = g_robot.bit;
    pad.buttons |= uint16_t(b & 0xFFFF);
    if (b & kLT) pad.lt = 255;
    if (b & kRT) pad.rt = 255;
    if (b & kLSLeft) pad.lx = -32767;
    if (b & kLSRight) pad.lx = 32767;
    if (b & kLSDown) pad.ly = -32767;
    if (b & kLSUp) pad.ly = 32767;
    if (b & kRSLeft) pad.rx = -32767;
    if (b & kRSRight) pad.rx = 32767;
    if (b & kRSDown) pad.ry = -32767;
    if (b & kRSUp) pad.ry = 32767;
    return true;
}
} // namespace InputTimer
