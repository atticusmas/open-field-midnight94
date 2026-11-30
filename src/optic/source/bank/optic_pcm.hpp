#ifndef OPTIC_PCM_HPP
#define OPTIC_PCM_HPP

namespace optic_pcm {
using i16 = __INT16_TYPE__;
using i32 = __INT32_TYPE__;
using u32 = __UINT32_TYPE__;
constexpr u32 discs = 8;
constexpr u32 zones = 3;
constexpr u32 samples = 16384;
constexpr u32 sample_mask = samples - 1;
constexpr u32 phase_mask = (samples << 16) - 1;
constexpr u32 bank_samples = discs * zones * samples;

struct Voice {
    const i16* pcm;
    u32 phase;
};

#if defined(__bfin__)
static_assert(sizeof(Voice) == 8, "The Blackfin reader voice owns only a pointer and phase");
#endif

inline constexpr u32 nearest_zone(u32 note) {
    return note <= 54 ? 0 : note <= 66 ? 1 : 2;
}

inline bool start(Voice& voice, const i16* bank, u32 length, u32 disc, u32 note) {
    voice = {nullptr, 0};
    if (!bank || length != bank_samples || disc >= discs || note > 127) return false;
    voice.pcm = bank + (disc * zones + nearest_zone(note)) * samples;
    return true;
}

inline constexpr i32 interpolate(i16 left, i16 right, u32 fraction) {
    // The weights sum to 65536. Even full-scale endpoints fit signed Q31.
    return static_cast<i32>(left) * static_cast<i32>(65536 - fraction) +
           static_cast<i32>(right) * static_cast<i32>(fraction);
}

inline i32 render(Voice& voice, u32 step_q16) {
    if (!voice.pcm) return 0;
    voice.phase = (voice.phase + step_q16) & phase_mask;
    const u32 index = voice.phase >> 16;
    return interpolate(voice.pcm[index], voice.pcm[(index + 1) & sample_mask], voice.phase & 65535);
}
}

extern "C" bool optic_v6_pcm_start(optic_pcm::Voice* voice, optic_pcm::u32 disc,
                                  optic_pcm::u32 note);
extern "C" bool optic_v6_pcm_render(optic_pcm::Voice* voice, optic_pcm::i32* output,
                                   const optic_pcm::u32* steps, optic_pcm::u32 frames);

#endif
