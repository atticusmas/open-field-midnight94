#pragma once
#include "../../common/fixed.hpp"
#include "../../common/numeric.hpp"
#include "bank/optic_pcm.hpp"
#include "sfz.hpp"

namespace optic_reader {
namespace {
using field_dsp::clamp;
using field_dsp::mul;
using field_dsp::unit;
constexpr unsigned unity = 32768, stock_source = 2;

struct Pitch { unsigned step, hz_q16; };
static constexpr Pitch midi_pitch[128] = {
#include "note_tables.inc"
};

inline unsigned midi_key(unsigned step) {
    unsigned lo = 0, hi = 127;
    while (lo < hi) {
        const unsigned mid = (lo + hi) >> 1;
        const unsigned boundary = (midi_pitch[mid].step + midi_pitch[mid + 1].step) >> 1;
        if (step <= boundary) hi = mid;
        else lo = mid + 1;
    }
    return lo;
}

inline unsigned rate_scale(unsigned rate, unsigned key) {
    // floor((rate << 32) / root_hz_16.16). Rate starts smaller than
    // the lowest denominator, and even the largest divisor doubles in 32 bits.
    const unsigned divisor = midi_pitch[key].hz_q16;
    unsigned result = 0, remainder = rate;
    for (unsigned bit = 0; bit < 32; ++bit) {
        remainder <<= 1;
        result <<= 1;
        if (remainder >= divisor) { ++result; remainder -= divisor; }
    }
    return result;
}

struct Rate { unsigned whole, partial; };
inline Rate block_rate(unsigned pitch, unsigned scale) {
    if (pitch > 0x7fffffffu) pitch = 0x7fffffffu;
#if defined(__bfin__)
    register unsigned low asm("R0") = pitch;
    register unsigned high asm("R1") = scale;
    asm("(R1:0) = R0 * R1 (IS,NS);" : "+d"(low), "+d"(high) : : "ASTAT");
    return {high, low};
#else
    const auto product = static_cast<__UINT64_TYPE__>(pitch) * scale;
    return {unsigned(product >> 32), unsigned(product)};
#endif
}

struct ColourLine { int low, worn, body, dc; };
struct Voice {
    optic_pcm::Voice disc;
    const optic_sfz::Region* region;
    const field_pcm::Wave* wav;
    unsigned bank, epoch, index, fraction, partial, seed, scale, rotor, fade;
    int colour, age, bloom, aperture, level_cut, drive_word;
    ColourLine left, right;
    bool active, held, primed;
};

inline void begin(Voice& v, unsigned serial) {
    v = {};
    v.seed = 0x91e10da5u ^ (serial * 2654435761u);
    v.held = true;
}
inline bool start_disc(Voice& v, unsigned disc, unsigned key) {
    constexpr unsigned scales[] = {11069503, 5534752, 2760262};
    v.bank = stock_source;
    v.scale = scales[optic_pcm::nearest_zone(key)];
    return v.active = optic_v6_pcm_start(&v.disc, disc, key);
}
inline void start_user(Voice& v, const optic_sfz::Region& r, const field_pcm::Wave& w, unsigned bank, unsigned epoch) {
    v.region = &r;
    v.wav = &w;
    v.bank = bank;
    v.epoch = epoch;
    v.index = r.offset;
    v.scale = r.scale;
    v.fade = 256;
    v.active = true;
}

struct Filter {
    int brightness, colour, wear_rate, shade, drive, depth, body_rate, target, bloom_rate, dust;
};
inline Filter controls(Voice& v, const int* values, int motion) {
    const int colour = values[0] == 32767 ? int(unity) : unit(values[0]);
    const int age = values[1] == 32767 ? int(unity) : unit(values[1]);
    const int bloom = values[3] == 32767 ? int(unity) : unit(values[3]);
    const int level_cut = (motion * 3) >> 2;
    if (!v.primed) {
        v.colour = colour;
        v.age = age;
        v.bloom = bloom;
        v.level_cut = level_cut;
        v.primed = true;
    } else {
        v.colour += (colour - v.colour) >> 3;
        v.age += (age - v.age) >> 3;
        v.bloom += (bloom - v.bloom) >> 3;
        const int delta = level_cut - v.level_cut;
        v.level_cut += (delta + (delta > 0 ? 3 : 0)) >> 2;
    }
    const int depth = (v.bloom + mul(v.bloom, v.bloom)) >> 1;
    const int dust = unit(values[5]);
    const int speed = 32767 - unit(values[7]);
    const int rate = 3 + mul(174, mul(mul(speed, speed), speed));
    const int drive = 4750 - (v.age >> 5);
    return {640 + (v.colour >> 2), v.colour, 9300 - (v.age >> 2), v.age >> 1,
            drive - mul(drive, v.level_cut), depth, 185 + (v.colour >> 7), v.held ? 32768 : 0,
            v.held ? rate : 1 + (rate >> 1), mul(dust, dust)};
}
inline int tick_aperture(int aperture, const Filter& settings) {
    const int diff = settings.target - aperture;
    return aperture + ((diff * settings.bloom_rate + (diff > 0 ? 32767 : 0)) >> 15);
}
inline int tick_line(ColourLine& line, const Filter& settings, int pcm, int grit, int closed) {
    line.low += mul(pcm - line.low, settings.brightness);
    const int colour = line.low + mul(pcm - line.low, settings.colour);
    line.worn += mul(colour - line.worn, settings.wear_rate);
    const int aged = clamp(colour + mul(line.worn - colour, settings.shade) + grit, -32767, 32767);
    line.body += mul(aged - line.body, settings.body_rate);
    const int opened = aged + mul(line.body - aged, closed);
    const int open = opened - mul(opened, closed >> 1);
    line.dc += (open - line.dc) >> 10;
    return mul(open - line.dc, settings.drive);
}
inline unsigned next_delta(Voice& v, Rate rate) {
    const unsigned old = v.partial;
    v.partial += rate.partial;
    return rate.whole + (v.partial < old);
}
inline int colour_grit(unsigned& seed, const Filter& settings) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    const int noise = int(seed >> 24) - 128;
    const int size = (seed & 2047u) ? 11 : 45;
    return mul(noise, settings.shade) + mul(noise * size, settings.dust);
}
inline int pcm16(const unsigned char* data, unsigned at, unsigned next, unsigned fraction) {
    const int a = field_pcm::signed16(data + at);
    const int b = field_pcm::signed16(data + next);
    return a + (((b - a) * int(fraction >> 1)) >> 15);
}

inline unsigned render_disc(Voice& v, Rate rate, const Filter& settings, int* output, unsigned count) {
    unsigned phase = v.disc.phase, peak = 0;
    auto line = v.left;
    int aperture = v.aperture;
    for (unsigned i = 0; i < count; ++i) {
        phase = (phase + next_delta(v, rate)) & optic_pcm::phase_mask;
        const unsigned idx = phase >> 16;
        const int pcm = optic_pcm::interpolate(v.disc.pcm[idx], v.disc.pcm[(idx + 1) & optic_pcm::sample_mask], phase & 65535u) >> 16;
        const int grit = colour_grit(v.seed, settings);
        aperture = tick_aperture(aperture, settings);
        const int value = tick_line(line, settings, pcm, grit, mul(32768 - aperture, settings.depth));
        const unsigned level = unsigned(value < 0 ? -value : value);
        if (level > peak) peak = level;
        output[i * 2] = output[i * 2 + 1] = value * 65536;
    }
    v.disc.phase = phase;
    v.left = line;
    v.aperture = aperture;
    return peak;
}

template<bool stereo>
inline unsigned render_sample(Voice& v, Rate rate, const Filter& settings, int* output, unsigned count) {
    const auto& z = *v.region;
    const auto* data = v.wav->data;
    const bool loop = z.loop == optic_sfz::continuous || (z.loop == optic_sfz::sustain && v.held);
    const unsigned boundary = loop ? z.loop_end : z.end;
    unsigned index = v.index, fraction = v.fraction, peak = 0;
    auto left = v.left, right = v.right;
    int aperture = v.aperture;
    for (unsigned i = 0; i < count; ++i) {
        int in_l = 0, in_r = 0;
        if (loop && index >= boundary) {
            const unsigned span = boundary - z.loop_start;
            const unsigned past = index - boundary;
            index = z.loop_start + (past < span ? past : past - field_dsp::divide(past, span) * span);
        }
        int grit = 0;
        const bool ended = index >= z.end;
        if (!ended) {
            const unsigned next = index + 1 < boundary ? index + 1 : loop ? z.loop_start : index;
            const unsigned x = index << (stereo ? 2 : 1), y = next << (stereo ? 2 : 1);
            in_l = pcm16(data, x, y, fraction);
            if (stereo) in_r = pcm16(data, x + 2, y + 2, fraction);
            fraction += next_delta(v, rate);
            index += fraction >> 16;
            fraction &= 65535u;
            grit = colour_grit(v.seed, settings);
        }
        aperture = tick_aperture(aperture, settings);
        const int closed = mul(32768 - aperture, settings.depth);
        int a = tick_line(left, settings, in_l, grit, closed);
        int b = stereo ? tick_line(right, settings, in_r, grit, closed) : a;
        if (ended) {
            a = (a * int(v.fade)) >> 8;
            b = (b * int(v.fade)) >> 8;
            if (v.fade) --v.fade;
        }
        const unsigned level = unsigned(a < 0 ? -a : a);
        const unsigned level_r = unsigned(b < 0 ? -b : b);
        if (level > peak) peak = level;
        if (level_r > peak) peak = level_r;
        output[i * 2] = a * 65536;
        output[i * 2 + 1] = b * 65536;
    }
    v.index = index;
    v.fraction = fraction;
    v.left = left;
    v.right = right;
    v.aperture = aperture;
    if (!loop && !v.fade) v.active = false;
    return peak;
}

inline unsigned render(Voice& v, const int* values, unsigned pitch, int* output, unsigned count, int motion) {
    const auto filter = controls(v, values, motion);
    const int warp = values[2] == 32767 ? int(unity) : unit(values[2]);
    const int rotor = field_dsp::sine_lut(v.rotor);
    const int drift = mul(mul(warp, warp), rotor) >> 4;
    const int delta = v.bank == stock_source ? mul(int(v.scale >> 8), drift) * 256
                                            : mul(int(v.scale >> 11), drift) * 2048;
    const unsigned scale = v.scale + unsigned(delta);
    const auto rate = block_rate(pitch, scale);
    const int flutter = unit(values[6]);
    v.rotor += 900000u + (unsigned(mul(flutter, flutter)) * 4561u >> 1);
    if (v.bank == stock_source) return render_disc(v, rate, filter, output, count);
    if (v.wav->channels == 2) return render_sample<true>(v, rate, filter, output, count);
    return render_sample<false>(v, rate, filter, output, count);
}
}
}
