#pragma once

namespace field_dsp {
inline int clamp(int x, int low, int high) {
    return x < low ? low : x > high ? high : x;
}
inline int unit(int x) { return clamp(x, 0, 32767); }
inline int mul(int a, int b) {
    // Q15 multiply. Callers keep the signed product within one word.
    return (a * b) >> 15;
}
inline int lerp(int a, int b, int fraction) {
    return a + mul(b - a, fraction);
}
inline int ramp(int a, int b, unsigned remaining) {
    return a + ((b - a) >> remaining);
}
inline unsigned noise(unsigned& state) {
    state = state * 1664525u + 1013904223u;
    return state;
}

struct Lowpass {
    // TPT two-pole state variable filter. Q15 signal and integrators.
    int a, b, c;
    int band, low;
    void clear() { a = b = c = band = low = 0; }
    void set(const short (&table)[17][33][3], int cutoff, int resonance, bool snap) {
        const unsigned f = unsigned(unit(cutoff)), q = unsigned(unit(resonance));
        const unsigned fi = f >> 10, qi = q >> 11;
        const int ft = int(f & 1023u) * 32, qt = int(q & 2047u) * 16;
        int* lanes[] = {&a, &b, &c};
        for (unsigned k = 0; k < 3; ++k) {
            const int l = lerp(table[qi][fi][k], table[qi][fi + 1][k], ft);
            const int h = lerp(table[qi + 1][fi][k], table[qi + 1][fi + 1][k], ft);
            const int next = lerp(l, h, qt);
            *lanes[k] = snap ? next : ramp(*lanes[k], next, 1);
        }
    }
    int tick(int input) {
        const int error = clamp(input - low, -32767, 32767);
        const int v1 = mul(a, band) + mul(b, error);
        const int v2 = low + mul(b, band) + mul(c, error);
        band = clamp(v1 * 2 - band, -25000, 25000);
        low = clamp(v2 * 2 - low, -25000, 25000);
        return clamp(v2, -25000, 25000);
    }
};

static constexpr short filter44100[17][33][3] = {
#include "filter44100.inc"
};

inline int triangle(unsigned phase) {
    const unsigned p = phase >> 16;
    return int(p < 32768u ? p * 2u : (65535u - p) * 2u) - 32767;
}
inline int sine(unsigned phase) {
    // One fixed quarter-circle approximation, mirrored by triangle().
    const int t = triangle(phase + 0x40000000u);
    const int x = t < 0 ? -t : t;
    const int y = 2 * x - mul(x, x);
    return t < 0 ? -y : y;
}
}
