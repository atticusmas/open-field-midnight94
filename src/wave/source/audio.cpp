#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize ("O3")
#endif
#include "build_r6e_card.h"
// Open-Field owns envelopes, mixing, and decimation. The standalone synth
// helpers remain available when building the desktop reference.
#if defined(__bfin__)
#define PPG_PACK_ENTRY_ONLY
#endif
#include "../../common/fixed.hpp"
#include "../../common/voice_drive.hpp"
#include "user_banks.hpp"
#include "edges.cpp"
#include "core/ppg_pack_synth.inc"

int wave_drive(unsigned slot);

struct WaveVoice {
    ppg_synth::StockVoice osc;
    field_dsp::Lowpass filter;
    const unsigned char* user;
    int last, blend_from, drive;
    unsigned fade;
};
static_assert(sizeof(WaveVoice) <= 224, "Wave voice storage in recipe");

template<bool user_table>
static void render_pairs(WaveVoice& state, int* out, unsigned step, const unsigned* table,
                         const unsigned char* user) {
    for (unsigned i = 0; i < 128; i += 2) {
        ppg_synth::prepare_stock<false>(state.osc);
        const int raw = ppg_synth::stock_sample<true, user_table, false>(state.osc, step, table, user);
        int sample = state.filter.tick(raw >> 16);
        if (state.fade) sample = field_dsp::lerp(sample, state.blend_from, int(state.fade--) * 256);
        state.last = sample;
        out[i] = out[i + 1] = sample * 65536;
    }
}

extern "C" void wave_render(const Op1fVoiceBlock* block) OP1F_NAMED("wave_render");
extern "C" void wave_render(const Op1fVoiceBlock* block) {
    using namespace ppg_synth;
    if (!block || !block->out) return;
    auto* state = static_cast<WaveVoice*>(block->state);
    if (block->bytes < 52 || !state || !block->values || block->frames != 128 || block->rate != 88200) {
        for (unsigned i = 0; i < block->frames; ++i) block->out[i] = 0;
        return;
    }
    auto* voice = &state->osc;
    int words[8] = {};
    for (unsigned i = 0; i < 4; ++i) words[i] = clamp(block->values[i], 0, 32767) << 16;
    words[2] = clamp(block->values[5], 0, 32767) << 16;
    words[4] = clamp(block->values[4], 0, 7) << 28;
    words[5] = clamp(block->values[7], 0, 4) << 28;
    const bool fresh = (block->events & OP1F_VOICE_FRESH) != 0;
    const bool begins = (block->events & OP1F_VOICE_BEGINS) != 0;
    const auto* user = wave_user_bank(block->slot);
    const int drive = wave_drive(block->slot);
    state->drive = fresh || begins ? drive : field_dsp::drive_slew(state->drive, drive);
    if (fresh) stock_initialize(*voice);
    if (fresh || begins) {
        state->filter.clear();
        state->user = user;
        state->last = state->blend_from = 0;
        state->fade = 0;
    }
    if (begins) stock_start(*voice, words);
    if (!begins && (state->user != user || (!user && voice->bank.frame.bank != unsigned(words[4]) >> 28))) {
        // Start from the last output when banks change. One bank is read in
        // the render loop, even when every held voice changes banks at once.
        state->fade = 127;
        state->blend_from = state->last;
        state->user = user;
    }
    state->filter.set(field_dsp::filter44100, block->values[2], block->values[6], begins);
    stock_controls(*voice, words, false, true);
    // Open-Field supplies one pitch for this block. Trial 12 evaluates one
    // sample per pair of native frames and the Field owns the final envelope.
    const unsigned pitch = block->step;
    const unsigned step = pitch + pitch;
    const unsigned previous = voice->last_pitch;
    const unsigned difference = previous < pitch ? pitch - previous : previous - pitch;
    const bool pitched = pitch && pitch <= 0x3fffffffu;
    if (!voice->active || !pitched) {
        for (unsigned i = 0; i < block->frames; i += 2) {
            if (voice->active) prepare_stock<false>(*voice);
            block->out[i] = block->out[i + 1] = 0;
        }
        return;
    }
    if (difference > (previous >> 10)) {
        voice->last_pitch = pitch;
        voice->spectral.pitch = field_pitch(pitch);
        voice->cached_pair_step = 0;
    }
    const auto* table = wave_tables_ready();
    if (user) {
        render_pairs<true>(*state, block->out, step, nullptr, user);
    } else if (table) {
        render_pairs<false>(*state, block->out, step, table, nullptr);
    } else {
        // Events are consumed above even while the shared table is pending.
        // Keep motion and phases advancing so a held note joins at its normal phase.
        for (unsigned i = 0; i < block->frames; i += 2) {
            prepare_stock<false>(*voice);
            stock_sample<false, false, false>(*voice, step, nullptr);
            block->out[i] = block->out[i+1] = 0;
        }
        return;
    }
    if (state->drive) {
        const field_dsp::VoiceDrive saturation(state->drive, 12);
        for (unsigned i = 0; i < block->frames; i += 2) {
            const int sample = saturation.sample(block->out[i] >> 16) * 65536;
            block->out[i] = block->out[i + 1] = sample;
        }
    }
}
