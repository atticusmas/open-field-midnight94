#pragma once
#include "build_r6e_card.h"
#include "fixed.hpp"

namespace field_ui {
constexpr unsigned blue = OP1F_COLOUR(124, 170, 203);
constexpr unsigned ochre = OP1F_COLOUR(178, 136, 89);
constexpr unsigned grey = OP1F_COLOUR(174, 179, 177);
constexpr unsigned red = OP1F_COLOUR(222, 91, 70);
constexpr unsigned cream = OP1F_COLOUR(221, 218, 196);
constexpr unsigned dark = OP1F_COLOUR(12, 16, 20);

static inline bool active(unsigned flags) {
    return (flags & (OP1F_SHOWN_UP | OP1F_SHOWN_COVERED)) == OP1F_SHOWN_UP;
}
static inline unsigned percent(int n) {
    return (99u * unsigned(field_dsp::unit(n)) + 16384u) >> 15;
}
static inline void digits(unsigned n, char (&out)[3]) {
    const unsigned tens = (n * 205u) >> 11;
    out[0] = char('0' + tens);
    out[1] = char('0' + n - 10u * tens);
    out[2] = 0;
}
static inline bool number(void* doc, const char* id, int value, bool left) {
    char s[3];
    digits(percent(value), s);
    return op1f_text_set(doc, id, s, 0, left ? OP1F_LEFT : OP1F_RIGHT) != 0;
}
static inline void text(void* doc, const char* anchor, const char* name, unsigned width = 0) {
    op1f_text_set(doc, anchor, name, width, OP1F_CENTRE);
}
static inline void show(void* part, bool visible) {
    if (part) op1f_show(part, visible);
}

struct Gesture {
    unsigned lane;
    int delta;
};
// Input runs on the key thread. The frame consumes the short queue in order
// and is the only writer of saved values and files.
struct Gestures {
    volatile unsigned read, write;
    Gesture event[16];
    __attribute__((always_inline)) inline void clear() {
        const unsigned mask = op1f_mask();
        read = write;
        op1f_unmask(mask);
    }
    __attribute__((always_inline)) inline bool push(unsigned lane, int delta = 0) {
        const unsigned mask = op1f_mask();
        const unsigned next = (write + 1u) & 15u;
        const bool room = next != read;
        if (room) {
            event[write] = {lane, delta};
            write = next;
        }
        op1f_unmask(mask);
        return room;
    }
    __attribute__((always_inline)) inline bool pop(Gesture& out) {
        const unsigned mask = op1f_mask();
        const bool pending = read != write;
        if (pending) {
            out = event[read];
            read = (read + 1u) & 15u;
        }
        op1f_unmask(mask);
        return pending;
    }
};
static inline unsigned browse(unsigned at, unsigned count, int turn, int& remainder) {
    const int total = remainder + field_dsp::clamp(turn, -32768, 32768);
    const int detents = total / 1024;
    remainder = total - detents * 1024;
    int next = int(at) + detents;
    while (next < 0) next += int(count);
    while (next >= int(count)) next -= int(count);
    return unsigned(next);
}
}
