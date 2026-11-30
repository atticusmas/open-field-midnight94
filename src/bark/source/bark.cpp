#include "build_r6e_card.h"
#include "portable/bark_families.hpp"

struct BarkVoice {
    bark_families::Voice kernel;
    unsigned voice_style;
    unsigned steel_phase[2], steel_energy;
    unsigned reserved[126]; // Preserve the published voice reservation and state layout.
};
static_assert(sizeof(BarkVoice)==560, "keep the card reservation in sync");
volatile unsigned bark_notes[8];

extern "C" void bark_render(const Op1fVoiceBlock* block) OP1F_NAMED("bark_render");
extern "C" void bark_render(const Op1fVoiceBlock* block) {
    int* out=block->out;
    auto* state=static_cast<BarkVoice*>(block->state);
    if(block->bytes<52 || !state || block->frames!=128 || !block->values) {
        for(unsigned i=0;i<2*block->frames;++i) out[i]=0;
        return;
    }
    if(block->events&OP1F_VOICE_FRESH) {
        state->kernel.active=0;
        state->kernel.wag=0;
    }
    if(block->events&OP1F_VOICE_BEGINS) {
        bark_families::start(state->kernel); // Match the native Bark excitation, with stock velocity downstream.
        state->voice_style=(unsigned(block->values[4])>>13) | (bark_contact::decode(block->values[6])<<2);
        const unsigned velocity=unsigned(block->velocity)>>24;
        state->steel_phase[0]=state->steel_phase[1]=0;
        state->steel_energy=velocity*velocity;
        if(block->slot<8) ++bark_notes[block->slot];
    }
    if(!state->kernel.active) {
        for(unsigned i=0;i<256;++i) out[i]=0;
        return;
    }
    const int* v=block->values;
    const int words[4]={v[0]*65536,v[1]*65536,v[2]*65536,v[3]*65536};
    bark_families::render(state->kernel,out,block->step,words,state->voice_style&3,state->voice_style>>2);
    if((state->voice_style>>2)==bark_contact::SpringSteel && state->steel_energy) {
        // Two untempered modes of the striker. A little key tracking
        // varies the exciter without retuning the original piano body.
        const unsigned step=block->step;
        const unsigned low=155826563u + (step>>1);  // 3.20 kHz + half the key
        const unsigned high=241052588u + (step>>2); // 4.95 kHz + quarter key
        const int prior=int(state->steel_energy);
        const int next=prior*30280>>15;
        const int strike=bark_families::clamp(v[1],0,32767);
        int energy=prior*128;
        for(unsigned i=0;i<128;++i) {
            const int a=bark_families::sine(state->steel_phase[0]);
            const int b=bark_families::sine(state->steel_phase[1]);
            const int ring=bark_families::mul((a+((b*5)>>3))>>1,energy>>7);
            const int attack=bark_families::mul(ring,1024+(strike>>3))*65536;
            // The EP's worst-case output is well inside these rails.
            out[i*2]+=attack;
            out[i*2+1]+=attack;
            energy+=next-prior;
            state->steel_phase[0]+=low;
            state->steel_phase[1]+=high;
        }
        state->steel_energy=unsigned(next);
    }
}
