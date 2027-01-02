#include "popin.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>

namespace Popin
{
namespace
{
constexpr uint64_t kGone = 8;           // not drawn for this many frames = it had left
constexpr uint32_t kSettle = 3;         // frames after a cut that only set the baseline
constexpr uint32_t kWatch = 20;         // frames an appearance is followed before it is reported
constexpr uint64_t kLoad = 150;         // frames a volume's switch can explain what appears in it
constexpr float kMinArea = 0.0002f;     // of the picture; smaller is not seen popping

float Overlap(float a0, float a1, float b0, float b1)
{
    return std::max(0.0f, std::min(a1, b1) - std::max(a0, b0));
}

float Area(const Sight& s) { return std::max(0.0f, s.x1 - s.x0) * std::max(0.0f, s.y1 - s.y0); }

// How much two boxes are the same box: shared area over total area.
float Same(const Sight& a, const Sight& b)
{
    const float both = Overlap(a.x0, a.x1, b.x0, b.x1) * Overlap(a.y0, a.y1, b.y0, b.y1);
    const float all = Area(a) + Area(b) - both;
    return all > 0 ? both / all : 0;
}

// The share of the picture the box covers. The picture is 2 x 2 in these coordinates.
float Visible(const Sight& s)
{
    return Overlap(s.x0, s.x1, -1, 1) * Overlap(s.y0, s.y1, -1, 1) / 4;
}

bool IsCut(const Camera& a, const Camera& b)
{
    if (!a.known || !b.known)
        return a.known != b.known;
    float dot = 0, move = 0;
    for (int i = 0; i < 3; ++i)
    {
        dot += a.forward[i] * b.forward[i];
        move += (a.eye[i] - b.eye[i]) * (a.eye[i] - b.eye[i]);
    }
    return dot < 0.985f || std::sqrt(move) > 1.5f ||
           std::fabs(a.zoom - b.zoom) > 0.05f * std::fabs(a.zoom);
}
}   // namespace

const char* CauseName(Cause c)
{
    switch (c)
    {
    case Cause::Renderer: return "renderer";
    case Cause::Swap: return "swap";
    case Cause::Side: return "side";
    case Cause::Distance: return "distance";
    case Cause::Middle: return "middle";
    }
    return "?";
}

void Tracker::EndFrame(uint64_t frame, const Camera& camera, float innerX, std::vector<Event>& out)
{
    const bool cut = !m_any || IsCut(m_camera, camera);
    m_camera = camera;
    if (cut)
    {
        // What was being watched is judged on the frames it had.
        for (const Pending& p : m_pending)
            if (p.frames >= 4 && p.seen * 5 >= p.frames * 4)
                out.push_back(p.e);
        m_pending.clear();
        ++m_shot;
        m_cuts += m_any;
        m_shotStart = frame;
        m_any = true;
    }
    const uint32_t shotAge = uint32_t(frame - m_shotStart);

    std::unordered_map<uint64_t, std::vector<Sight>> drawn;
    std::unordered_map<uint64_t, bool> left;
    for (const Sight& s : m_now)
        if (s.skipped)
            left[s.mesh] = true;
        else
            drawn[s.mesh].push_back(s);
    m_now.clear();
    std::erase_if(m_switches, [&](const Switch& s) { return s.frame + kLoad < frame; });

    for (Pending& p : m_pending)
    {
        ++p.frames;
        p.seen += drawn.count(p.e.sight.mesh) ? 1 : 0;
    }

    for (const auto& [id, sights] : drawn)
    {
        Mesh& m = m_meshes[id];
        const bool gone = !m.lastDrawn || frame - m.lastDrawn > kGone;
        const Sight* fresh = nullptr;
        if (gone || m.skipped)
            fresh = &*std::max_element(sights.begin(), sights.end(),
                [](const Sight& a, const Sight& b) { return Visible(a) < Visible(b); });
        else if (sights.size() > m.boxes.size())
        {
            // One more copy of a mesh that is already there: the one that no old box explains.
            float least = 0.3f;
            for (const Sight& s : sights)
            {
                if (s.place != Place::Exact)
                    continue;
                float best = 0;
                for (const Sight& o : m.boxes)
                    best = std::max(best, Same(s, o));
                if (best < least)
                {
                    least = best;
                    fresh = &s;
                }
            }
        }
        // Our own skips are reported in a new shot too: the title did ask for the object.
        if (fresh && (shotAge >= kSettle || (m.skipped && shotAge)))
        {
            Event e;
            e.frame = frame;
            e.shotAge = shotAge;
            e.sight = *fresh;
            e.again = m.shotSeen == m_shot;
            e.area = fresh->place == Place::None ? -1 : Visible(*fresh);
            e.skippedFrames = m.skipped;
            const float cx = (fresh->x0 + fresh->x1) / 2;
            const bool crossesInner = fresh->x0 < -innerX || fresh->x1 > innerX;
            if (m.skipped)
                e.cause = Cause::Renderer;
            else if (fresh->place != Place::None && innerX < 0.999f &&
                     (std::fabs(cx) > innerX || crossesInner))
                e.cause = Cause::Side;
            if (!m.skipped && fresh->place != Place::None)
                for (const auto& [oid, o] : m_meshes)
                {
                    if (oid == id || o.lastDrawn + 1 != frame || drawn.count(oid))
                        continue;
                    for (const Sight& b : o.boxes)
                        if (b.place != Place::None && Same(*fresh, b) > 0.5f)
                            e.cause = Cause::Swap;
                }
            if (fresh->place != Place::None)
            {
                const auto away = [&](const float* p) {
                    float d = 0;
                    for (int i = 0; i < 3; ++i)
                        d += (fresh->world[i] - p[i]) * (fresh->world[i] - p[i]);
                    return std::sqrt(d);
                };
                if (camera.known)
                    e.distance = away(camera.eye);
                // Volumes lie inside each other: the smallest one around the object says the most.
                for (const Switch& s : m_switches)
                    if (s.nowNear && s.frame <= frame && away(s.centre) <= s.radius &&
                        (e.switchAge < 0 || s.radius < e.by.radius))
                    {
                        e.by = s;
                        e.switchAge = int32_t(frame - s.frame);
                    }
                if (e.switchAge >= 0 && e.cause == Cause::Middle)
                    e.cause = Cause::Distance;
            }
            // Cut off by the picture's edge with less than half of it inside: it is coming into view.
            const float whole = Area(*fresh) / 4;
            const bool entering = fresh->place != Place::None && e.area < whole / 2;
            if (e.area < 0 || (e.area >= kMinArea && !entering) || m.skipped)
                m_pending.push_back({ e, 1, 1 });
        }
    }
    for (auto& [id, sights] : drawn)
    {
        Mesh& m = m_meshes[id];
        m.lastDrawn = frame;
        m.shotSeen = m_shot;
        m.skipped = 0;
        m.boxes = std::move(sights);
    }
    for (const auto& [id, yes] : left)
        if (!drawn.count(id))
            ++m_meshes[id].skipped;

    // What has been gone for a minute is forgotten, or a long session would only get slower.
    if (frame % 600 == 0)
        std::erase_if(m_meshes, [&](const auto& m) { return !m.second.skipped && m.second.lastDrawn + 3600 < frame; });

    for (size_t i = 0; i < m_pending.size();)
    {
        const Pending& p = m_pending[i];
        if (p.frames < kWatch)
        {
            ++i;
            continue;
        }
        if (p.seen * 5 >= p.frames * 4)
            out.push_back(p.e);
        m_pending[i] = m_pending.back();
        m_pending.pop_back();
    }
}

// --- the instrument ------------------------------------------------------------------------------
namespace
{
constexpr size_t kPictures = 40;        // kept in memory: kWatch, the lag of the readback, and spare
constexpr uint32_t kPictureWidth = 960;
// About 5 MB each. Play reports far more than a cutscene does, so it has a budget of its own and a
// picture every few seconds at most: a long session must not run out before the next cutscene.
constexpr unsigned kMaxCutscene = 1000, kMaxPlay = 300;
constexpr uint64_t kPlayGap = 300;      // frames

struct Picture
{
    uint64_t frame = 0;
    uint32_t w = 0, h = 0;
    std::vector<uint8_t> rgb;
};

const char* Dir()
{
    static const char* dir = [] {
        const char* e = std::getenv("CZ_VK_POPIN");
        if (!e || !*e)
            return static_cast<const char*>(nullptr);
        std::error_code ec;
        std::filesystem::create_directories(e, ec);
        fprintf(stderr, "[popin] CZ_VK_POPIN: reporting objects that appear in the middle of a shot to "
                        "%s. A DIAGNOSTIC arm: no frame time from this run counts\n", e);
        return e;
    }();
    return dir;
}

Tracker g_tracker;
Picture g_pictures[kPictures];
std::vector<Event> g_waiting;           // reported, and their pictures not written yet
std::mutex g_nameMutex;
std::string g_scene = "-";
std::mutex g_voteMutex;                 // the two below
std::unordered_map<uint32_t, Switch> g_votes;
std::vector<Switch> g_switched;         // since the last EndFrame
uint64_t g_frames = 0, g_sights = 0, g_placed[3] = {}, g_onScreen = 0, g_events = 0;
unsigned g_files = 0, g_playFiles = 0;
uint64_t g_lastPlay = 0;
uint64_t g_lastPixels = 0;
bool g_cutscene = false;

const Picture* Find(uint64_t frame)
{
    const Picture& p = g_pictures[frame % kPictures];
    return p.frame == frame && p.w ? &p : nullptr;
}

void DrawBox(std::vector<uint8_t>& rgb, uint32_t stride, const Picture& p, uint32_t top, const Sight& s)
{
    const auto px = [&](float v, uint32_t n) {
        return int(std::clamp(v, 0.0f, 1.0f) * float(n - 1));
    };
    const int x0 = px((s.x0 + 1) / 2, p.w), x1 = px((s.x1 + 1) / 2, p.w);
    const int y0 = px((1 - s.y1) / 2, p.h), y1 = px((1 - s.y0) / 2, p.h);
    const auto dot = [&](int x, int y) {
        uint8_t* at = &rgb[(size_t(y) + top) * stride + size_t(x) * 3];
        at[0] = 255;
        at[1] = s.place == Place::Exact ? 40 : 200;     // red: sure of the place. Yellow: about there
        at[2] = 40;
    };
    for (int x = x0; x <= x1; ++x)
        dot(x, y0), dot(x, y1);
    for (int y = y0; y <= y1; ++y)
        dot(x0, y), dot(x1, y);
}

// Four pictures in a column: two frames before, one before, the frame it appeared in, and that one
// again with the boxes. The first three are clean, so that a script can tell a sudden change from the
// camera's: the outlines are a change too, and in a small box they are all of it.
void WritePicture(uint64_t frame, const std::vector<Event>& events, bool cutscene)
{
    if (cutscene ? g_files - g_playFiles >= kMaxCutscene
                 : g_playFiles >= kMaxPlay || (g_lastPlay && frame < g_lastPlay + kPlayGap))
        return;
    const Picture* at[3] = { Find(frame - 2), Find(frame - 1), Find(frame) };
    std::vector<uint8_t> rgb;
    for (const Picture* p : at)
        if (!p || !at[2] || p->w != at[2]->w || p->h != at[2]->h)
            return;
    for (const Picture* p : { at[0], at[1], at[2], at[2] })
        rgb.insert(rgb.end(), p->rgb.begin(), p->rgb.end());
    const Picture& now = *at[2];
    for (const Event& e : events)
        if (e.frame == frame && e.sight.place != Place::None)
            DrawBox(rgb, now.w * 3, now, now.h * 3, e.sight);
    char path[512];
    snprintf(path, sizeof path, "%s/popin_%06llu.ppm", Dir(), (unsigned long long)frame);
    if (FILE* f = fopen(path, "wb"))
    {
        fprintf(f, "P6\n%u %u\n255\n", now.w, now.h * 4);
        fwrite(rgb.data(), 1, rgb.size(), f);
        fclose(f);
        ++g_files;
        if (!cutscene)
        {
            ++g_playFiles;
            g_lastPlay = frame;
        }
    }
}
}   // namespace

bool Armed()
{
    static const bool on = Dir() != nullptr;
    return on;
}

void See(const Sight& s)
{
    ++g_sights;
    ++g_placed[int(s.place)];
    g_onScreen += s.place != Place::None && Visible(s) > 0;
    g_tracker.See(s);
}

void NoteFile(const std::string& guestPath)
{
    if (!Armed())
        return;
    const size_t at = guestPath.find("anim\\cinematic\\");
    if (at == std::string::npos)
        return;
    std::lock_guard<std::mutex> lock(g_nameMutex);
    g_scene = guestPath.substr(at + 15);
}

void NoteVote(Switch s)
{
    std::lock_guard<std::mutex> lock(g_voteMutex);
    const auto [it, first] = g_votes.try_emplace(s.volume, s);
    Switch& was = it->second;
    // A zone that is loaded again can leave another volume at the same address.
    const bool same = was.radius == s.radius && std::equal(s.centre, s.centre + 3, was.centre);
    if (!first && same && was.nowNear != s.nowNear)
        g_switched.push_back(s);
    was = s;
}

void EndFrame(uint64_t frame, const Camera& camera, float innerX, bool cutscene)
{
    static FILE* csv = [] {
        const std::string path = std::string(Dir()) + "/popin.csv";
        FILE* f = fopen(path.c_str(), "w");
        if (f)
            fprintf(f, "frame,shot_age,cause,placed,area_pct,x0,y0,x1,y1,skipped_frames,again,indices,"
                       "mesh,vs,ps,cutscene,last_scene_file,distance,world_x,world_y,world_z,switch_age,switch_volume,"
                       "switch_limit,switch_distance\n");
        else
            fprintf(stderr, "[popin] cannot write %s: nothing will be reported\n", path.c_str());
        return f;
    }();
    static FILE* switches = [] {
        const std::string path = std::string(Dir()) + "/switches.csv";
        FILE* f = fopen(path.c_str(), "w");
        if (f)
            fprintf(f, "frame,volume,near,limit,distance,x,y,z,radius\n");
        else
            fprintf(stderr, "[popin] cannot write %s\n", path.c_str());
        return f;
    }();
    g_cutscene = cutscene;
    std::vector<Switch> switched;
    {
        std::lock_guard<std::mutex> lock(g_voteMutex);
        switched.swap(g_switched);
    }
    for (Switch& s : switched)
    {
        s.frame = frame;
        g_tracker.Note(s);
        if (switches)
            fprintf(switches, "%llu,%08x,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n", (unsigned long long)frame, s.volume,
                    int(s.nowNear), s.limit, s.distance, s.centre[0], s.centre[1], s.centre[2], s.radius);
    }
    if (switches && !switched.empty())
        fflush(switches);
    std::vector<Event> events;
    g_tracker.EndFrame(frame, camera, innerX, events);
    std::string scene;
    {
        std::lock_guard<std::mutex> lock(g_nameMutex);
        scene = g_scene;
    }
    static const char* const places[] = { "no", "about", "yes" };
    for (const Event& e : events)
    {
        if (csv)
            fprintf(csv, "%llu,%u,%s,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%u,%d,%u,%016llx,%016llx,%016llx,%d,%s,"
                         "%.2f,%.2f,%.2f,%.2f,%d,%08x,%.2f,%.2f\n",
                    (unsigned long long)e.frame, e.shotAge, CauseName(e.cause), places[int(e.sight.place)],
                    e.area * 100, e.sight.x0, e.sight.y0, e.sight.x1, e.sight.y1, e.skippedFrames, int(e.again),
                    e.sight.indexCount, (unsigned long long)e.sight.mesh, (unsigned long long)e.sight.vs,
                    (unsigned long long)e.sight.ps, int(cutscene), scene.c_str(), e.distance, e.sight.world[0],
                    e.sight.world[1], e.sight.world[2], e.switchAge, e.by.volume, e.by.limit, e.by.distance);
        g_waiting.push_back(e);
    }
    g_events += events.size();
    if (csv && !events.empty())
        fflush(csv);
    // The share on screen is the check on the boxes: the title culls, so a low one means they are wrong.
    if (++g_frames % 600 == 0)
        fprintf(stderr, "[popin] %llu frames, %llu cuts, %llu reports, %u pictures | %llu draws: %.0f%% placed, "
                        "%.0f%% about, %.0f%% not; %.0f%% of the placed on screen\n",
                (unsigned long long)g_frames, (unsigned long long)g_tracker.Cuts(), (unsigned long long)g_events,
                g_files, (unsigned long long)g_sights, 100.0 * g_placed[2] / std::max<uint64_t>(1, g_sights),
                100.0 * g_placed[1] / std::max<uint64_t>(1, g_sights),
                100.0 * g_placed[0] / std::max<uint64_t>(1, g_sights),
                100.0 * g_onScreen / std::max<uint64_t>(1, g_placed[1] + g_placed[2]));
}

void Pixels(uint64_t frame, const uint8_t* px, uint32_t w, uint32_t h)
{
    if (!px || !w || !h)
        return;
    Picture& p = g_pictures[frame % kPictures];
    p.frame = frame;
    p.w = std::min(w, kPictureWidth);
    p.h = std::max(1u, uint32_t(uint64_t(h) * p.w / w));
    p.rgb.resize(size_t(p.w) * p.h * 3);
    uint8_t* to = p.rgb.data();
    for (uint32_t y = 0; y < p.h; ++y)
    {
        const uint8_t* row = px + size_t(uint64_t(y) * h / p.h) * w * 4;
        for (uint32_t x = 0; x < p.w; ++x, to += 3)
        {
            const uint8_t* from = row + size_t(uint64_t(x) * w / p.w) * 4;
            to[0] = from[0];
            to[1] = from[1];
            to[2] = from[2];
        }
    }
    g_lastPixels = frame;
    while (!g_waiting.empty())
    {
        const uint64_t f = g_waiting.front().frame;
        if (f > g_lastPixels)
            break;
        WritePicture(f, g_waiting, g_cutscene);
        std::erase_if(g_waiting, [&](const Event& e) { return e.frame == f; });
    }
}
}   // namespace Popin
