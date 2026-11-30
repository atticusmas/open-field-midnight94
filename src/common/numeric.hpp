#pragma once

namespace field_dsp {
// Bounded unsigned division for block/control changes. No target libgcc
// dependency and no use in a per-sample loop.
static inline unsigned divide(unsigned n, unsigned d) {
    if (!d || d > n) return 0;
    unsigned place = 1;
    while (d <= (n >> 1)) { d <<= 1; place <<= 1; }
    unsigned answer = 0;
    do {
        if (n >= d) { answer |= place; n -= d; }
        d >>= 1;
        place >>= 1;
    } while (place);
    return answer;
}

static const short sine_quarter[257] = {
#include "sine_quarter.inc"
};
static inline int sine_lut(unsigned phase) {
    const unsigned quadrant = phase >> 30;
    unsigned f = phase & 0x3fffffffu;
    if (quadrant & 1u) f = 0x40000000u - f;
    const unsigned row = f >> 22;
    const int first = sine_quarter[row];
    const int value = row == 256 ? first :
        first + ((sine_quarter[row+1]-first)*int((f>>7)&32767u)>>15);
    return quadrant < 2 ? value : -value;
}
}
