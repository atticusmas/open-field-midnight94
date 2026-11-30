#pragma once
#include "../../common/pcm_wave.hpp"

namespace optic_sfz {
namespace {
constexpr unsigned max_samples = 48, max_regions = 64, map_bytes = 16384;
constexpr unsigned wav_bytes = 2u * 1024 * 1024, arena_bytes = 12u * 1024 * 1024;
constexpr unsigned unset = 0xffffffffu;

enum Loop : unsigned char { no_loop, one_shot, continuous, sustain };

struct Region {
    unsigned offset, end, loop_start, loop_end, scale;
    unsigned char low, high, soft, hard, root, sample;
    Loop loop;
};
struct Sample {
    char name[40];
    field_pcm::Wave wave;
};
struct Instrument {
    Region regions[max_regions];
    Sample samples[max_samples];
    unsigned count, files;
};

inline void copy(char (&out)[40], const char* in) {
    unsigned n = 0;
    while (n < 39 && in[n]) { out[n] = in[n]; ++n; }
    out[n] = 0;
}
inline bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline bool word(char c) {
    const char lower = field_pcm::lower(c);
    return (lower >= 'a' && lower <= 'z') || (c >= '0' && c <= '9') || c == '_';
}
struct Span {
    const char* begin;
    unsigned count;
    bool is(const char* expected) const {
        unsigned i = 0;
        while (i < count && expected[i] && field_pcm::lower(begin[i]) == expected[i]) ++i;
        return i == count && !expected[i];
    }
};
inline bool number(Span text, unsigned& out, unsigned limit) {
    if (!text.count) return false;
    out = 0;
    for (unsigned i = 0; i < text.count; ++i) {
        const char c = text.begin[i];
        if (c < '0' || c > '9' || out > limit) return false;
        out = out * 10 + unsigned(c - '0');
    }
    return out <= limit;
}
inline bool note(Span text, unsigned& out) {
    if (number(text, out, 127)) return true;
    if (text.count < 2) return false;
    const char key = field_pcm::lower(text.begin[0]);
    if (key < 'a' || key > 'g') return false;
    constexpr int semitones[] = {9, 11, 0, 2, 4, 5, 7};
    unsigned i = 1, octave = 0;
    int semitone = semitones[key - 'a'];
    if (text.begin[i] == '#' || field_pcm::lower(text.begin[i]) == 'b') semitone += text.begin[i++] == '#' ? 1 : -1;
    const bool negative = i < text.count && text.begin[i] == '-';
    if (negative) ++i;
    if (!number({text.begin + i, text.count - i}, octave, 9)) return false;
    const int midi = (1 + (negative ? -int(octave) : int(octave))) * 12 + semitone;
    if (midi < 0 || midi > 127) return false;
    out = unsigned(midi);
    return true;
}

struct Defaults {
    char name[40]{};
    Region zone = {0, unset, unset, unset, 0, 0, 127, 1, 127, 60, 0, no_loop};
};

class Parser {
    const char* next;
    const char* end;
    enum Header { none, control, global, master, group, region } header = none;
    Defaults all, master_values, group_values, values;
    Instrument& result;

    bool comment(const char* at) const {
        return end - at >= 2 && at[0] == '/' && at[1] == '/';
    }
    void skip() {
        while (next < end) {
            if (space(*next)) ++next;
            else if (comment(next)) { while (next < end && *next != '\n') ++next; }
            else break;
        }
    }
    bool opcode(const char* at) const {
        const char* start = at;
        while (at < end && word(*at)) ++at;
        if (at == start) return false;
        while (at < end && (*at == ' ' || *at == '\t')) ++at;
        return at < end && *at == '=';
    }
    Span value() {
        const char* start = next;
        if (*next == '"') {
            start = ++next;
            while (next < end && *next != '"' && *next != '\n' && *next != '\r') ++next;
            if (next == end || *next != '"') return {start, 0};
            return {start, unsigned(next++ - start)};
        }
        while (next < end && *next != '<' && *next != '\r' && *next != '\n' && !comment(next)) {
            if (space(*next)) {
                const char* after = next;
                while (after < end && (*after == ' ' || *after == '\t')) ++after;
                if (opcode(after)) break;
            }
            ++next;
        }
        const char* last = next;
        while (last > start && space(last[-1])) --last;
        return {start, unsigned(last - start)};
    }

    const char* save_region() {
        if (header != region) return nullptr;
        if (!values.name[0]) return "region needs sample";
        if (result.count >= max_regions) return "over 64 regions";
        Region z = values.zone;
        if (z.low > z.high || z.soft > z.hard) return "bad key or velocity range";
        for (unsigned i = 0; i < result.count; ++i) {
            const Region& old = result.regions[i];
            if (z.low <= old.high && old.low <= z.high && z.soft <= old.hard && old.soft <= z.hard)
                return "overlapping regions";
        }
        unsigned sample = 0;
        while (sample < result.files && !field_pcm::equal(result.samples[sample].name, values.name)) ++sample;
        if (sample == result.files) {
            if (sample == max_samples) return "over 48 samples";
            copy(result.samples[result.files++].name, values.name);
        }
        z.sample = static_cast<unsigned char>(sample);
        result.regions[result.count++] = z;
        return nullptr;
    }

    const char* section(Span name) {
        if (const char* message = save_region()) return message;
        if (name.is("control")) header = control;
        else if (name.is("global")) { header = global; master_values = group_values = all; }
        else if (name.is("master")) { header = master; master_values = all; group_values = all; }
        else if (name.is("group")) { header = group; group_values = master_values; }
        else if (name.is("region")) { header = region; values = group_values; }
        else return "unsupported SFZ section";
        return nullptr;
    }

    const char* setting(Span key, Span text) {
        if (header == control) {
            if (key.is("default_path")) return text.is("./") || text.is(".\\") ? nullptr : "prepare nested folders";
            return "unsupported SFZ control";
        }
        if (header == none) return "expected SFZ section";
        Defaults& d = header == global ? all : header == master ? master_values : header == group ? group_values : values;
        Region& z = d.zone;
        unsigned n = 0;
        if (key.is("sample")) {
            if (text.count >= sizeof d.name) return "sample name too long";
            for (unsigned i = 0; i < text.count; ++i) {
                if (!text.begin[i]) return "bad WAV name";
                d.name[i] = text.begin[i];
            }
            d.name[text.count] = 0;
            if (!field_pcm::filename(d.name)) return "use flat PCM16 WAVs";
        } else if (key.is("key") || key.is("lokey") || key.is("hikey") || key.is("pitch_keycenter")) {
            if (!note(text, n)) return "bad MIDI key";
            if (key.is("key") || key.is("lokey")) z.low = static_cast<unsigned char>(n);
            if (key.is("key") || key.is("hikey")) z.high = static_cast<unsigned char>(n);
            if (key.is("key") || key.is("pitch_keycenter")) z.root = static_cast<unsigned char>(n);
        } else if (key.is("lovel") || key.is("hivel")) {
            if (!number(text, n, 127)) return "bad velocity";
            if (key.is("lovel")) z.soft = static_cast<unsigned char>(n);
            else z.hard = static_cast<unsigned char>(n);
        } else if (key.is("offset") || key.is("end") || key.is("loop_start") || key.is("loop_end")) {
            if (!number(text, n, wav_bytes / 2)) return "bad sample offset";
            if (key.is("offset")) z.offset = n;
            else if (key.is("end")) z.end = n;
            else if (key.is("loop_start")) z.loop_start = n;
            else z.loop_end = n;
        } else if (key.is("loop_mode")) {
            if (text.is("no_loop")) z.loop = no_loop;
            else if (text.is("one_shot")) z.loop = one_shot;
            else if (text.is("loop_continuous")) z.loop = continuous;
            else if (text.is("loop_sustain")) z.loop = sustain;
            else return "unsupported loop mode";
        } else return "unsupported SFZ opcode";
        if (header == global) master_values = group_values = all;
        if (header == master) group_values = master_values;
        return nullptr;
    }

public:
    Parser(const char* data, unsigned bytes, Instrument& out) : next(data), end(data + bytes), result(out) {}
    const char* parse() {
        result.count = result.files = 0;
        if (end - next >= 3 && static_cast<unsigned char>(next[0]) == 0xef &&
            static_cast<unsigned char>(next[1]) == 0xbb && static_cast<unsigned char>(next[2]) == 0xbf) next += 3;
        for (;;) {
            skip();
            if (next == end) break;
            const char* start = next;
            if (*next == '<') {
                start = ++next;
                while (next < end && word(*next)) ++next;
                if (next == end || *next != '>') return "bad SFZ section";
                const Span name{start, unsigned(next++ - start)};
                if (const char* error = section(name)) return error;
                continue;
            }
            while (next < end && word(*next)) ++next;
            const Span key{start, unsigned(next - start)};
            skip();
            if (!key.count || next == end || *next++ != '=') return "bad SFZ assignment";
            while (next < end && (*next == ' ' || *next == '\t')) ++next;
            if (next == end) return "missing SFZ value";
            const Span item = value();
            if (!item.count) return "missing SFZ value";
            if (const char* error = setting(key, item)) return error;
        }
        if (const char* error = save_region()) return error;
        return result.count ? nullptr : "no SFZ regions";
    }
};

inline const Region* choose(const Instrument& map, unsigned key, unsigned velocity) {
    for (unsigned i = 0; i < map.count; ++i) {
        const Region& z = map.regions[i];
        if (key >= z.low && key <= z.high && velocity >= z.soft && velocity <= z.hard) return &z;
    }
    return nullptr;
}
}
}
