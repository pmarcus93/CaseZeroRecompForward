#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>

// The sound waiting to be played: stereo float frames, filled by the render-driver pump and
// emptied by the output device's callback.
//
// SDL has a queue of its own (SDL_QueueAudio), and this port used it until 2027-01-01. It plays
// silence when it runs dry and tells nobody, so a player's "the sound cuts out" left nothing in
// the log. This one counts every frame it could not supply. Checked by tools/audio_reserve_test.cpp.
class AudioRing
{
public:
    explicit AudioRing(size_t capacityFrames) : m_buf(capacityFrames * 2), m_cap(capacityFrames) {}

    // False, and nothing stored, when the frames do not fit.
    bool Push(const float* stereo, size_t frames)
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (m_count + frames > m_cap)
            return false;
        Copy(frames, (m_read + m_count) % m_cap, [&](size_t at, size_t done, size_t n) {
            memcpy(&m_buf[at * 2], stereo + done * 2, n * 2 * sizeof(float));
        });
        m_count += frames;
        m_started = true;
        return true;
    }

    // Always fills `out`, with silence where there is no sound to give.
    void Pull(float* out, size_t frames)
    {
        std::lock_guard<std::mutex> lock(m_lock);
        const size_t got = std::min(frames, m_count);
        Copy(got, m_read, [&](size_t at, size_t done, size_t n) {
            memcpy(out + done * 2, &m_buf[at * 2], n * 2 * sizeof(float));
        });
        m_read = (m_read + got) % m_cap;
        m_count -= got;
        const size_t missing = frames - got;
        if (missing)
            memset(out + got * 2, 0, missing * 2 * sizeof(float));
        // Silence before the first sound is not a dropout: the device opens ahead of the game's mixer.
        if (!m_started)
            return;
        // A long one spans many pulls and is heard as one, so it counts once.
        if (missing && !m_dry)
            ++m_gaps.count;
        m_gaps.missingFrames += missing;
        m_dry = missing != 0;
    }

    size_t Queued() const
    {
        std::lock_guard<std::mutex> lock(m_lock);
        return m_count;
    }

    struct Gaps
    {
        uint64_t count = 0;
        uint64_t missingFrames = 0;
    };
    // What went missing since the last call.
    Gaps TakeGaps()
    {
        std::lock_guard<std::mutex> lock(m_lock);
        const Gaps g = m_gaps;
        m_gaps = {};
        return g;
    }

private:
    // Runs `f` over the one or two runs that `frames` starting at `at` make in the ring.
    template <class F> void Copy(size_t frames, size_t at, F f)
    {
        const size_t first = std::min(frames, m_cap - at);
        if (first)
            f(at, 0, first);
        if (frames > first)
            f(0, first, frames - first);
    }

    mutable std::mutex m_lock;
    std::vector<float> m_buf;
    size_t m_cap, m_read = 0, m_count = 0;
    bool m_started = false, m_dry = false;
    Gaps m_gaps;
};
