#pragma once
#include "field_ui.hpp"

namespace field_ui {

// The released input API sends 1024 counts per detent. Keep sub-detent
// motion, with independent carry for each parameter and modifier.
inline int detents(int counts, int& remainder) {
    const int total = remainder + field_dsp::clamp(counts, -128 * 1024, 128 * 1024);
    const int steps = total / 1024;
    remainder = total - steps * 1024;
    return steps;
}

struct PanelTurns {
    struct Move { int offset, low, high; bool pending; };
    Move moves[8];
    int remainder[8][2];
    unsigned owner;

    void shown(unsigned place, unsigned flags) {
        const unsigned next = active(flags) ? place + 1 : 0;
        const unsigned mask = op1f_mask();
        if (next != owner) {
            for (unsigned i = 0; i < 8; ++i) {
                moves[i].pending = false;
                remainder[i][0] = remainder[i][1] = 0;
            }
            owner = next;
        }
        op1f_unmask(mask);
    }

    int take(const Op1fInput& event, unsigned lane, int low = 0, int high = 32767) {
        if (event.what != OP1F_TURN || event.key >= 4) return 0;
        const unsigned fine = event.shift != 0;
        const unsigned mask = op1f_mask();
        if (!owner) {
            op1f_unmask(mask);
            return 0;
        }
        const int steps = detents(event.turn, remainder[lane][fine]);
        if (steps) {
            auto& next = moves[lane];
            if (!next.pending) next = {0, low, high, true};
            // Compose bounded turns so reversing at an end stop works even
            // when both gestures arrive within the same display frame.
            const int delta = steps * (fine ? 328 : 983);
            next.low = field_dsp::clamp(next.low + delta, low, high);
            next.high = field_dsp::clamp(next.high + delta, low, high);
            next.offset = next.low == next.high ? 0 : next.offset + delta;
        }
        op1f_unmask(mask);
        return 1;
    }

    void apply(const Op1fCard* card, unsigned place) {
        for (unsigned lane = 0; lane < 8; ++lane) {
            const unsigned mask = op1f_mask();
            auto& pending = moves[lane];
            if (owner != place + 1 || !pending.pending) {
                op1f_unmask(mask);
                continue;
            }
            const Move move = pending;
            pending.pending = false;
            op1f_unmask(mask);
            int base = 0;
            if (!op1f_param_get(card, 0, place, lane, &base)) {
                const int next = field_dsp::clamp(base + move.offset, move.low, move.high);
                if (next != base) op1f_param_set(card, 0, place, lane, next);
            }
        }
    }

    template<class Intercept>
    void apply(const Op1fCard* card, unsigned place, Intercept intercept) {
        for (unsigned lane = 0; lane < 8; ++lane) {
            const unsigned mask = op1f_mask();
            auto& pending = moves[lane];
            if (owner != place + 1 || !pending.pending) {
                op1f_unmask(mask);
                continue;
            }
            const Move move = pending;
            pending.pending = false;
            op1f_unmask(mask);
            if (intercept(lane, move)) continue;
            int base = 0;
            if (!op1f_param_get(card, 0, place, lane, &base)) {
                const int next = field_dsp::clamp(base + move.offset, move.low, move.high);
                if (next != base) op1f_param_set(card, 0, place, lane, next);
            }
        }
    }
};

inline int signed_percent(int value) {
    const int scaled = field_dsp::clamp(value, -16384, 16383) * 99;
    const unsigned mag = unsigned(scaled < 0 ? -scaled : scaled);
    const int amount = int((mag + 8192) >> 14);
    return scaled < 0 ? -amount : amount;
}

inline bool signed_number(void* doc, const char* id, int value, bool left) {
    const int amount = signed_percent(value);
    char number[3];
    digits(unsigned(amount < 0 ? -amount : amount), number);
    const char sign = amount == 0 ? ' ' : amount < 0 ? '-' : '+';
    const char text[] = {sign, number[0], number[1], 0};
    return op1f_text_set(doc, id, text, 0, left ? OP1F_LEFT : OP1F_RIGHT) != 0;
}

}
