#include "build_r6e_card.h"

extern "C" void wave_render(const Op1fVoiceBlock*) OP1F_NAMED("wave_render");
extern void wave_tables_frame();
extern "C" const Op1fCard op1f_card_wave OP1F_NAMED("op1f_card_wave");
extern "C" const Op1fCard op1f_card_wave = {};

namespace {
alignas(32) unsigned edges[8 * 128 * 96];
alignas(8) unsigned states[6][56];
alignas(4) short wav[64 * 256];
int audio[128];
bool user;
int drive;

unsigned cycles() {
    unsigned result;
    asm volatile("%0 = CYCLES;" : "=d"(result) : : "memory");
    return result;
}
}

extern "C" void* op1f_memory(const Op1fCard*, unsigned ask) {
    return ask == 1 ? edges : nullptr;
}

const unsigned char* wave_user_bank(unsigned) {
    return user ? reinterpret_cast<const unsigned char*>(wav) : nullptr;
}
int wave_drive(unsigned) { return drive; }

extern "C" {
unsigned wave_stats[6][7];
void wave_bench() {
    for (unsigned i = 0; i < 32; ++i) wave_tables_frame();
    for (unsigned i = 0; i < 64 * 256; ++i) {
        const int position = int(i & 255u) - 128;
        const int second = int((i * 3u) & 255u) - 128;
        wav[i] = short(position * (110 + int(i >> 8)) + 29 * second);
    }
    constexpr unsigned pitch[6] = {3184978, 5356516, 10678309, 21426064, 42852128, 85704256};
    for (unsigned scenario = 0; scenario < 6; ++scenario) {
        user = scenario == 2 || scenario == 3 || scenario == 5;
        const bool driven = scenario >= 4;
        const bool stressed = driven || (scenario & 1u) != 0;
        drive = driven ? 32767 : 0;
        auto* result = wave_stats[scenario];
        result[5] = 2166136261u;
        for (unsigned tick = 0; tick < 320; ++tick) {
            int v[8] = {9830,14745,28700,8192,0,16384,4800,0};
            if (stressed) {
                v[0] = int((tick * 2049u) & 32767u);
                v[1] = 32767;
                v[2] = int((tick * 2793u) & 32767u);
                v[3] = 32767;
                v[4] = int((tick >> 2) & 7u);
                v[5] = int((tick * 1999u) & 32767u);
                v[6] = 32767;
                v[7] = int((tick >> 3) & 1u) ? 4 : 2;
            }
            for (unsigned i = 0; i < 6; ++i) {
                const unsigned events = !(tick & 63u) ? OP1F_VOICE_FRESH | OP1F_VOICE_BEGINS :
                                        (tick & 63u) == 46u ? OP1F_VOICE_ENDS : 0;
                const unsigned step = pitch[i] + (stressed ? (tick & 15u) * (pitch[i] >> 10) : 0);
                const Op1fVoiceBlock block = {sizeof(Op1fVoiceBlock), 0, i, 128, 88200, audio, v,
                                              step, 96 << 24, events, 60211200, 1, states[i]};
                const unsigned start = cycles();
                wave_render(&block);
                const unsigned used = cycles() - start;
                ++result[0];
                if (used > result[1]) result[1] = used;
                result[2] += used;
                if (used > 80000) ++result[3];
                if (used > 120000) ++result[4];
                for (int out : audio) {
                    result[5] = (result[5] ^ unsigned(out)) * 16777619u;
                    const unsigned peak = out < 0 ? 0u - unsigned(out) : unsigned(out);
                    if (peak > result[6]) result[6] = peak;
                }
            }
        }
    }
}
}
