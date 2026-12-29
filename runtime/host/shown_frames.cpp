// See shown_frames.h.
#include "shown_frames.h"

#include <algorithm>
#include <cmath>

namespace
{
// Real times were 0.0001 ms off the grid (75 Hz LG on an M4 Pro). The room is for the refresh rate,
// which macOS rounds: it calls 74.991 Hz 75.
constexpr double kGridShare = 0.0015;
constexpr int kBelieve = 16;       // made-up times pass by luck about one time in four

template <typename T, int N> T Median(const T (&from)[N], uint32_t count)
{
    T v[N];
    const int n = int(std::min<uint32_t>(count, N));
    std::copy(from, from + n, v);
    std::nth_element(v, v + n / 2, v + n);
    return v[n / 2];
}
} // namespace

const char* LateFrame_Text(LateFrame late)
{
    switch (late)
    {
        case LateFrame::Game: return "The game or the renderer handed it over late";
        case LateFrame::Gpu: return "The GPU finished it late";
        case LateFrame::Screen: return "Ready in time, but the system showed it late";
        case LateFrame::No: break;
    }
    return "";
}

ShownFrames::Result ShownFrames::Next(const Frame& f, uint64_t refreshNs)
{
    Result out;
    if (!refreshNs || !f.shownNs)
    {
        Reset();
        return out;
    }
    const Frame before = m_last[0];
    const bool follows = m_lasts && f.id == before.id + 1 && f.shownNs > before.shownNs;
    if (!follows)
        m_lasts = 0;
    std::copy_backward(m_last, m_last + 3, m_last + 4);
    m_last[0] = f;
    m_lasts = std::min(m_lasts + 1, 4);
    if (!follows)
        return out;                // a missing frame: nothing to measure from

    const double refresh = double(refreshNs), gap = double(f.shownNs - before.shownNs);
    // A 120 Hz ProMotion panel also shows frames on half refreshes.
    const double step = refresh < 10e6 ? refresh / 2 : refresh;
    const double steps = std::max(1.0, std::round(gap / step));
    if (std::fabs(gap - steps * step) > gap * kGridShare)
    {
        m_onGrid = 0;
        m_count = m_spares = 0;
        return out;
    }
    const int held = std::max(1, int(std::lround(gap / refresh)));
    const int usual = m_count ? Median(m_held, m_count) : held;
    const int64_t work = f.doneNs > f.callNs ? int64_t(f.doneNs - f.callNs) : 0;
    const int64_t usualWork = m_count ? Median(m_work, m_count) : work;
    const int64_t spare = int64_t(f.shownNs) - int64_t(f.doneNs);

    if (++m_onGrid >= kBelieve)
    {
        out.real = true;
        out.ms = gap / 1e6;
        if (held > usual)
        {
            // What it had left at the refresh it should have made.
            const int64_t had = spare - int64_t((held - usual) * refresh);
            int64_t needed = int64_t(refresh * 1.25);
            for (uint32_t i = 0; i < std::min<uint32_t>(m_spares, kKept); ++i)
                needed = std::min(needed, m_spare[i]);
            // The call against its schedule, over the last few frames: small delays add up.
            int64_t behind = 0;
            for (int i = 1; i < m_lasts; ++i)
                behind = std::max(behind, int64_t(f.callNs) - int64_t(m_last[i].callNs) -
                                              int64_t(i * usual * refresh));
            // A GPU that needs longer than a frame lasts makes the calls late too, because the
            // renderer waits for it: then it is the cause, however late the call. Each of the
            // frames before this one must show it, since one heavy frame is not a GPU that
            // cannot keep up.
            bool gpuBound = f.doneNs && m_lasts > 2;
            for (int i = 1; i + 1 < m_lasts; ++i)
                gpuBound = gpuBound && double(int64_t(m_last[i].doneNs) -
                                              int64_t(std::max(m_last[i].callNs,
                                                               m_last[i + 1].doneNs))) >
                                           usual * refresh;
            if (f.doneNs && had >= needed)
                out.late = LateFrame::Screen;
            else if (gpuBound)
                out.late = LateFrame::Gpu;
            else
                out.late = f.doneNs && work - usualWork > behind ? LateFrame::Gpu : LateFrame::Game;
        }
    }
    m_held[m_count % kKept] = held;
    m_work[m_count % kKept] = work;
    ++m_count;
    if (f.doneNs && held <= usual)
        m_spare[m_spares++ % kKept] = spare;
    return out;
}
