#pragma once
#include "panel_turns.hpp"

namespace field_ui {

// The engine API has eight native lanes. Shift+Blue can use a kept member
// when that lane is already needed for a selector or a modulation target.
class KeptDrive {
    const char* key;
    unsigned pending = 255;
    volatile int words[8]{};

public:
    static constexpr unsigned lane = 4;

    constexpr explicit KeptDrive(const char* name) : key(name) {}

    int value(unsigned slot) const { return slot < 8 ? words[slot] : 0; }

    void changed(unsigned where, unsigned slot, unsigned how) {
        if (where == OP1F_KEEP_SYNTH && slot < 8 && how != OP1F_KEPT_SAVED)
            pending |= 1u << slot;
    }

    void restore(const Op1fCard* card) {
        const unsigned loads = pending;
        pending = 0;
        for (unsigned slot = 0; slot < 8; ++slot) if (loads & (1u << slot)) {
            char text[6];
            const int bytes = op1f_value_get(card, OP1F_KEEP_SYNTH, slot, key, text, sizeof text);
            int amount = 0;
            bool valid = bytes > 0 && bytes < int(sizeof text);
            if (valid) for (int i = 0; i < bytes; ++i) {
                if (text[i] < '0' || text[i] > '9') { valid = false; break; }
                amount = amount * 10 + text[i] - '0';
            }
            words[slot] = valid && amount <= 32767 ? amount : 0;
        }
    }

    void apply(const Op1fCard* card, unsigned slot, PanelTurns& turns) {
        turns.apply(card, slot, [&](unsigned selected, const PanelTurns::Move& turn) {
            if (selected != lane) return false;
            const int current = value(slot);
            const int next = field_dsp::clamp(current + turn.offset, turn.low, turn.high);
            if (next != current) {
                char text[6];
                char* end = text + sizeof text;
                *--end = '\0';
                unsigned n = unsigned(next);
                do {
                    *--end = char('0' + n % 10);
                    n /= 10;
                } while (n);
                // Save an explicit zero so overwriting a sound can clear its Drive.
                // Publish audio state only after the sound accepted the write.
                if (op1f_value_set(card, OP1F_KEEP_SYNTH, slot, key, end) == 0)
                    words[slot] = next;
            }
            return true;
        });
    }
};
}
