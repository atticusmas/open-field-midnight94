#pragma once
#include "fixed.hpp"

namespace field_dsp {

// Ease held notes toward new turns.
inline int drive_slew(int current, int target) {
    const int delta = target - current;
    const int distance = delta < 0 ? -delta : delta;
    const int step = (distance + 7) >> 3;
    return current + (delta < 0 ? -step : step);
}

// Q15 soft saturation on each voice, before the Field's envelope and mix.
// The cubic meets its ceiling with zero slope. A 3/4 output trim leaves
// about 2.5 dB for six coherent voices at full Drive. Lower settings retain
// part of the clean signal while push rises. Zero skips the stage.
struct VoiceDrive {
    int gain_q10, wet_q15;

    VoiceDrive(int amount, int curve)
        : gain_q10(1024 + ((amount * 3072 + mul(amount, amount) * curve * 1024) >> 15)),
          wet_q15(clamp(amount + (amount >> 1), 0, 32768)) {}

    int sample(int input) const {
        const int hot = clamp((input * gain_q10 + 512) >> 10, -8192, 8192);
        const int square = (hot * hot) >> 13;
        const int third = (square * 2731 + 4096) >> 13;
        const int shaped = hot - ((hot * third + 4096) >> 13);
        return lerp(input, shaped - (shaped >> 2), wet_q15);
    }
};
}
