#pragma once
#include "build_r6e_card.h"
#include "pcm_wave.hpp"

namespace field_pcm {
// The frame thread scans at most one WAV per frame. Accepted buffers are
// published once and retained until restart. The audio thread never owns I/O
// and never reads a buffer being reused or overwritten.
template<unsigned slots, unsigned file_room, bool wavetable>
struct Shelf {
    struct Entry {
        Wave wave;
        char name[40];
    };
    Entry entries[slots];
    char names[2560];
    unsigned file_count, offset, size;
    bool scanning, scanned;
    unsigned rejected;
    unsigned char* memory;

    __attribute__((always_inline)) inline void frame(const Op1fCard* card, unsigned ask, unsigned folder) {
        if (scanned && !scanning) return;
        if (!memory) memory = static_cast<unsigned char*>(op1f_memory(card, ask));
        if (!memory) return;
        if (!scanning) {
            const int n = op1f_list(card, folder, names, sizeof names);
            if (n < 0) return;
            file_count = unsigned(n);
            offset = rejected = 0;
            scanning = scanned = true;
        }
        while (file_count && size < slots && offset < sizeof names) {
            const auto* name = names + offset;
            --file_count;
            unsigned len = 0;
            while (offset < sizeof names && names[offset]) { ++offset; ++len; }
            if (offset == sizeof names) break;
            ++offset;
            if (len > 39 || !filename(name) || find(name)) continue;
            auto* destination = memory + size * file_room;
            const int bytes = op1f_read(card, folder, name, destination, file_room);
            const Wave wave = bytes > 0 ? parse(destination, unsigned(bytes)) : Wave{};
            if (!wave.data || (wavetable && (wave.channels != 1 || wave.frames != 16384))) {
                ++rejected;
                return;
            }
            Entry& e = entries[size++];
            for (unsigned i = 0; i <= len; ++i) e.name[i] = name[i];
            e.wave = wave;
            return;
        }
        scanning = false;
    }
    void rescan() { scanned = scanning = false; }
    const Entry* find(const char* name) const {
        for (unsigned i = 0; i < size; ++i) if (equal(entries[i].name, name)) return &entries[i];
        return nullptr;
    }
};

static inline const char* kept_name(const Op1fCard* card, unsigned slot, const char* key, char (&name)[40],
                                    const char* extension = ".wav") {
    char json[42]{};
    const int n = op1f_value_get(card, OP1F_KEEP_SYNTH, slot, key, json, sizeof json);
    if (n < 3 || n >= int(sizeof json) || json[0] != '"' || json[n - 1] != '"') return nullptr;
    for (int i = 1; i < n - 1; ++i) name[i - 1] = json[i];
    name[n - 2] = 0;
    return filename(name, extension) ? name : nullptr;
}
static inline bool store_name(const Op1fCard* card, unsigned slot, const char* key, const char* name) {
    if (!name) return op1f_value_set(card, OP1F_KEEP_SYNTH, slot, key, nullptr) >= 0;
    char json[42] = {'"'};
    unsigned n = 1;
    while (*name && n < sizeof json - 2) json[n++] = *name++;
    json[n++] = '"';
    json[n] = 0;
    return op1f_value_set(card, OP1F_KEEP_SYNTH, slot, key, json) >= 0;
}
}
