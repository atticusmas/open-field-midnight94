#include "optic.cpp"

extern "C" const Op1fCard op1f_card_optic = {};

namespace {
alignas(8) Voice states[6];
alignas(4) short sample[8192][2];
int audio[256];
bool driven;

unsigned cycles() {
    unsigned result;
    asm volatile("%0 = CYCLES;" : "=d"(result) : : "memory");
    return result;
}
}

extern "C" int op1f_value_get(const Op1fCard*, unsigned, unsigned slot, const char*, char* out, unsigned) {
    if (slot || !driven) return OP1F_NO_FILE;
    constexpr char max[] = "32767";
    for (unsigned i = 0; i < sizeof max; ++i) out[i] = max[i];
    return 5;
}

extern "C" {
unsigned optic_stats[4][7];
void optic_bench() {
    for (unsigned i = 0; i < 8192; ++i) {
        sample[i][0] = short(int(i & 255u) * 198 - 25344);
        sample[i][1] = short(int((i * 3u) & 511u) * 91 - 23296);
    }
    const unsigned scale = optic_reader::rate_scale(44100, 60);
    auto& bank = banks[0];
    bank.epoch = bank.data.count = bank.data.files = 1;
    bank.data.regions[0] = {0,8191,16,7900,scale,0,127,1,127,60,0,continuous};
    bank.data.samples[0].wave = {reinterpret_cast<const unsigned char*>(sample),8192,44100,2};
    for (unsigned scene = 0; scene < 4; ++scene) {
        const bool stereo = (scene & 1u) != 0;
        driven = scene >= 2;
#ifdef PROBE_DRIVE
        drive.changed(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
        drive.restore(&op1f_card_optic);
#endif
        source[0] = stereo ? 1 : 0;
        notes = 0;
        auto* result = optic_stats[scene];
        result[5] = 2166136261u;
        for (unsigned tick = 0; tick < 320; ++tick) {
            const unsigned attack = tick & 63u;
            const unsigned disc = (tick >> 6) & 7u;
            disc_lane[0] = (disc << 16) | (disc * disc_step);
            const unsigned events = !attack ? OP1F_VOICE_FRESH | OP1F_VOICE_BEGINS :
                                    attack == 46 ? OP1F_VOICE_ENDS : 0;
            int values[8] = {24576, int((tick * 1591u) & 32767u), 32767, 32767,
                             int((disc_lane[0] + tick * 31u) & 32767u), 32767, 32767, 16384};
            for (unsigned voice = 0; voice < 6; ++voice) {
                const unsigned step = optic_reader::midi_pitch[48 + voice * 5].step;
                const Op1fVoiceBlock block = {sizeof(Op1fVoiceBlock),0,voice,128,88200,audio,
                                              values,step,96<<24,events,60211200,1,&states[voice]};
                const unsigned start = cycles();
                optic_render(&block);
                const unsigned used = cycles() - start;
                ++result[0];
                if (used > result[1]) result[1] = used;
                result[2] += used;
                if (used > 80000) ++result[3];
                if (used > 120000) ++result[4];
                for (int word : audio) {
                    result[5] = (result[5] ^ unsigned(word)) * 16777619u;
                    const unsigned peak = word < 0 ? 0u - unsigned(word) : unsigned(word);
                    if (peak > result[6]) result[6] = peak;
                }
            }
        }
    }
}
}
