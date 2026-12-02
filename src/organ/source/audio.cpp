#if defined(__GNUC__) && !defined(__clang__)
// O3 without unroll-loops: the same cycles in the simulator and about 40 % less
// code (organ_render 7.1 KB against 11.6 KB), which the unit's caches feel.
#pragma GCC optimize ("O3")
#endif

#include "build_r6e_card.h"
#include "organ_drive.hpp"
#include "organ_rotor.hpp"
#include "waves.hpp"
#include "contributions/organ-drive-smoothing/baseline/source/organ_control_product_20261109/tone.hpp"

namespace {
constexpr unsigned render_frames = 128;
constexpr unsigned voice_bytes = 452;

struct Voice {
    organ_fast::Voice tone;
    organ_rotor::Lane cabinet;
    unsigned active;
    unsigned drive_word;
};
static_assert(sizeof(Voice) == voice_bytes, "Match Organ voice storage to recipe");

unsigned word(int value, unsigned high = 32767) {
    return value <= 0 ? 0 : unsigned(value) >= high ? high : unsigned(value);
}

void silence(volatile int* out, unsigned samples) {
    for (unsigned sample = 0; sample < samples; ++sample) out[sample] = 0;
}

// One CSYNC as the render's last step (the freeze advisory of 2026-11-30 for
// loops that keep their state in memory): it changes no register and no
// memory, so the sound is the same bit for bit.
inline void settle() {
#if defined(__bfin__) || defined(__BFIN__)
    asm volatile("csync;");
#endif
}

// The drive and the cabinet for a block whose drive did not move: one curve,
// known when compiled, and the cabinet's state in locals. render() left the dry
// samples in out[192..255]; sample s writes out[4s..4s+3], which never reaches
// a dry sample not yet read (4s + 3 < 192 + s + 1 for every s < 64).
template <organ_drive::Curve curve>
void cabinet(organ_drive::Plan plan, int* out, organ_rotor::Lane& state, organ_rotor::Cursor& rotor) {
    plan.curve = curve;
    organ_rotor::Lane lane = state;
    organ_rotor::Cursor cursor = rotor;
    for (unsigned sample = 0; sample < render_frames / 2; ++sample) {
        const int input = organ_drive::apply(plan, out[192 + sample]);
        int left, right;
        organ_rotor::stereo_pair(lane, cursor, input, left, right);
        out[4 * sample] = out[4 * sample + 2] = left;
        out[4 * sample + 1] = out[4 * sample + 3] = right;
    }
    state = lane;
    rotor = cursor;
}
}

extern "C" void organ_render(const Op1fVoiceBlock* block) OP1F_NAMED("organ_render");
extern "C" void organ_render(const Op1fVoiceBlock* block) {
    if (!block || block->bytes < sizeof(Op1fVoiceBlock) || !block->out) return;
    auto* voice = static_cast<Voice*>(block->state);
    if (!voice || block->frames != render_frames || block->rate != 88200 || !block->values) {
        const unsigned frames = block->frames < render_frames ? block->frames : render_frames;
        silence(block->out, 2 * frames);
        return;
    }
    if (block->events & OP1F_VOICE_FRESH) {
        organ_fast::initialize(voice->tone);
        voice->cabinet = {};
        voice->active = 0;
    }
    if (block->events & OP1F_VOICE_BEGINS) {
        organ_fast::start(voice->tone);
        voice->cabinet = {};
        voice->active = 1;
        voice->drive_word = word(block->values[5]);
    }
    const int* values = block->values;
    organ_rotor::set_spin(word(values[7]));
    const auto* rows = organ_waves::ready();
    if (!rows || !voice->active || !block->step || block->step >= 0x40000000u) {
        silence(block->out, 2 * render_frames);
        return;
    }
    // Convert the Field's one 88.2 kHz phase step to the approved
    // oscillator's 44.1 kHz step. The cabinet also processes one sample pair
    // at a time. The host keeps the envelope, glide and voice sum.
    organ::Controls controls;
    controls.value[organ::LOW] = word(values[1]);
    controls.value[organ::MIDDLE] = word(values[2]);
    controls.value[organ::HIGH] = word(values[3]);
    controls.value[organ::SPIN] = word(values[7]);
    controls.value[organ::TYPE] = word(values[4], 5);
    controls.value[organ::GRIT] = word(values[5]);
    controls.value[organ::PERC] = word(values[6]);
    controls.value[organ::VIBE] = word(values[0]);
    if (!organ_fast::render(voice->tone, block->out, block->step * 2, controls, rows)) return;

    const unsigned raw_drive = word(values[5]);
    const auto drive = organ_drive::prepare(raw_drive);
    const bool drive_changed = raw_drive != voice->drive_word;
    const auto previous = drive_changed ? organ_drive::prepare(voice->drive_word) : drive;
    voice->drive_word = raw_drive;
    auto cursor = organ_rotor::begin_block(voice->cabinet);
    int* const out = block->out;
    if (!drive_changed) {
        switch (drive.curve) {
        case organ_drive::Curve::off: cabinet<organ_drive::Curve::off>(drive, out, voice->cabinet, cursor); break;
        case organ_drive::Curve::first: cabinet<organ_drive::Curve::first>(drive, out, voice->cabinet, cursor); break;
        case organ_drive::Curve::second: cabinet<organ_drive::Curve::second>(drive, out, voice->cabinet, cursor); break;
        case organ_drive::Curve::both: cabinet<organ_drive::Curve::both>(drive, out, voice->cabinet, cursor); break;
        default: cabinet<organ_drive::Curve::continuous>(drive, out, voice->cabinet, cursor); break;
        }
        settle();
        return;
    }
    organ_rotor::Lane lane = voice->cabinet;
    for (unsigned sample = 0; sample < render_frames / 2; ++sample) {
        const unsigned n = 4 * sample;
        const int dry = out[192 + sample];
        int input = organ_drive::apply(sample < 32 ? previous : drive, dry);
        if (sample != 0 && sample != 63) {
            // Fade the old curve to dry and bring in the new one. One curve
            // per pair keeps the cost bounded when the rocker moves quickly.
            const int mix = sample < 32 ? 31 - int(sample) : int(sample) - 32;
            input = dry + (((input >> 5) - (dry >> 5)) * mix);
        }
        int left, right;
        organ_rotor::stereo_pair(lane, cursor, input, left, right);
        out[n] = out[n + 2] = left;
        out[n + 1] = out[n + 3] = right;
    }
    voice->cabinet = lane;
    settle();
}
