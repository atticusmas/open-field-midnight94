#include "optic_pcm.hpp"

// The assembler links the original generated V6 PCM into read-only memory.
extern "C" const optic_pcm::i16 optic_v6_bank[optic_pcm::bank_samples];

extern "C" bool optic_v6_pcm_start(optic_pcm::Voice* voice, optic_pcm::u32 disc,
                                  optic_pcm::u32 note) {
    return voice && optic_pcm::start(*voice, optic_v6_bank, optic_pcm::bank_samples, disc, note);
}

extern "C" bool optic_v6_pcm_render(optic_pcm::Voice* voice, optic_pcm::i32* output,
                                   const optic_pcm::u32* steps, optic_pcm::u32 frames) {
    if (!voice || !output || !steps || frames > 128) return false;
    for (optic_pcm::u32 frame = 0; frame < frames; ++frame) {
        output[frame] = optic_pcm::render(*voice, steps[frame]);
    }
    return true;
}
