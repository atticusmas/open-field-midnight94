#pragma once

namespace field_pcm {
struct Wave {
    const unsigned char* data;
    unsigned frames, rate, channels;
};

static inline unsigned u16(const unsigned char* p) {
    return unsigned(p[0]) | (unsigned(p[1]) << 8);
}
static inline unsigned u32(const unsigned char* p) {
    return u16(p) | (u16(p + 2) << 16);
}
static inline int signed16(const unsigned char* p) {
    const unsigned n = u16(p);
    return int(n ^ 32768u) - 32768;
}
static inline bool tag(const unsigned char* p, const char* four) {
    return p[0] == four[0] && p[1] == four[1] && p[2] == four[2] && p[3] == four[3];
}
static inline Wave parse(const unsigned char* file, unsigned size) {
    if (size < 12 || !tag(file, "RIFF") || !tag(file + 8, "WAVE")) return {};
    const unsigned span = u32(file + 4);
    if (span < 4 || span > size - 8) return {};
    const unsigned end = span + 8;
    unsigned rate = 0, channels = 0, data_size = 0;
    const unsigned char* data = nullptr;
    unsigned at = 12;
    for (; end - at >= 8;) {
        const auto* chunk = file + at;
        const unsigned count = u32(chunk + 4);
        at += 8;
        if (count > end - at || (count & 1u) > end - at - count) return {};
        if (tag(chunk, "fmt ")) {
            if (channels || count < 16 || u16(chunk + 8) != 1 || u16(chunk + 22) != 16) return {};
            channels = u16(chunk + 10);
            rate = u32(chunk + 12);
            if ((channels != 1 && channels != 2) || rate < 8000 || rate > 96000 ||
                u16(chunk + 20) != 2 * channels || u32(chunk + 16) != rate * 2 * channels) return {};
        }
        if (tag(chunk, "data")) {
            if (data) return {};
            data = file + at;
            data_size = count;
        }
        at += count + (count & 1u);
    }
    if (at != end || !channels || !data || !data_size || (data_size & (2 * channels - 1u))) return {};
    return {data, data_size >> (channels == 2 ? 2 : 1), rate, channels};
}

static inline char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
static inline bool equal(const char* a, const char* b) {
    while (*a && lower(*a) == lower(*b)) { ++a; ++b; }
    return lower(*a) == lower(*b);
}
static inline bool filename(const char* name, const char* extension = ".wav") {
    unsigned length = 0;
    for (; name[length]; ++length) {
        // Keep exact disk names and round-trip them as a simple JSON string.
        if (length >= 39 || name[length] < 32 || name[length] > 126 ||
            name[length] == '"' || name[length] == '\\' || name[length] == '/') return false;
    }
    return length > 4 && name[0] != '.' && equal(name + length - 4, extension);
}

static inline const char* display_name(const char* name, char (&label)[40], const char* extension = ".wav") {
    unsigned length = 0;
    while (length < sizeof label && name[length]) ++length;
    if (length <= 4 || length == sizeof label || !equal(name + length - 4, extension)) return name;

    const unsigned stem = length - 4;
    for (unsigned i = 0; i < stem; ++i) label[i] = name[i];
    label[stem] = '\0';
    return label;
}
}
