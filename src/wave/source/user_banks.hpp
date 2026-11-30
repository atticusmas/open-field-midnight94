#pragma once
#include "../../common/pcm_wave.hpp"

const unsigned char* wave_user_bank(unsigned slot);

inline int wave_user_read(const unsigned char* data, unsigned frame15, unsigned phase) {
    // The retained motion engine expresses position as 0..15 in Q16.
    // 4.2x maps it to all 64 WaveEdit frames, including frame 63.
    const unsigned frame64 = frame15 * 4u + (frame15 + 2u) / 5u;
    const unsigned f = frame64 >> 16;
    const unsigned next = f < 63 ? f + 1 : f;
    const unsigned p = phase >> 24, follow = (p + 1u) & 255u;
    const int t = int((phase >> 9) & 32767u);
    const auto* a = data + f * 512u;
    const auto* b = data + next * 512u;
    const int lo = field_pcm::signed16(a + 2 * p);
    const int hi = field_pcm::signed16(b + 2 * p);
    const int x = lo + (((field_pcm::signed16(a + 2 * follow) - lo) * t) >> 15);
    const int y = hi + (((field_pcm::signed16(b + 2 * follow) - hi) * t) >> 15);
    return (x + (((y - x) * int((frame64 >> 1) & 32767u)) >> 15)) * 32768;
}
