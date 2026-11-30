#pragma once
#include "../../common/fixed.hpp"
#include "../../common/numeric.hpp"

namespace virus_dsp {
using namespace field_dsp;

struct Oscillator {
    unsigned phase, step, width, inverse;
    void set(unsigned increment) {
        step=increment;
        width=(increment>>16)+1;
        inverse=divide(32767u<<8,width);
    }
    int correction(unsigned p) const {
        if(p<width) {
            const int t=int((p*inverse)>>8);
            const int v=32767-t;
            return -mul(v,v);
        }
        if(p>65535u-width) {
            const int t=int(((65535u-p)*inverse)>>8);
            const int v=32767-t;
            return mul(v,v);
        }
        return 0;
    }
    int saw() const {
        const unsigned p=phase>>16;
        return int(p)-32768-correction(p);
    }
    int pulse(unsigned duty) const {
        const unsigned p=phase>>16;
        const unsigned edge=(p-duty)&65535u;
        return (p<duty?26600:-26600)+correction(p)-correction(edge);
    }
};

struct Filter : Lowpass {
    int band_fraction, low_fraction;

    void clear() {
        Lowpass::clear();
        band_fraction=low_fraction=0;
    }
    int tick(int input) {
        const int error=clamp(input-low,-32767,32767);
        const int db=(a-32768)*band+b*error;
        const int dl=b*band+c*error;
        const int result=low+((dl+16384)>>15);
        // Retain the fractional integrator increments. Dropping them each
        // sample can stop a quiet low-cutoff ring even with negligible damping.
        const int next_band=db+band_fraction, next_low=dl+low_fraction;
        band=clamp(band+(next_band>>14),-25000,25000);
        low=clamp(low+(next_low>>14),-25000,25000);
        band_fraction=next_band&16383;
        low_fraction=next_low&16383;
        return clamp(result,-25000,25000);
    }
};

struct Voice {
    Oscillator osc[3];
    Filter filter;
    int envelope, env_velocity;
    int contour_lp, contour_hp, shape, spread, drive, sub, secondary;
    int last_output, fade_from;
    unsigned sub_phase, last_step, fade, slot;
    bool started, held, active;
};
static_assert(sizeof(Voice)<=144,"Virus per-voice size");
struct Meter { unsigned energy, edge, envelope, phase; };

// Use the original cutoff curve and damping through 81%. The last rows
// approach a lossless two-pole response while the SVF still bounds its state.
static constexpr short high_resonance[3][33][3] = {
#include "high_resonance.inc"
};
static inline const short (&filter_row(unsigned q))[33][3] {
    return q < 14 ? filter44100[q] : high_resonance[q-14];
}
static inline void set_filter(Lowpass& filter,int cutoff,int resonance,bool snap) {
    const unsigned f=unsigned(unit(cutoff)), fi=f>>10, qi=unsigned(resonance)>>11;
    const int ft=int(f&1023)*32, qt=(resonance&2047)*16;
    const auto& lower=filter_row(qi);
    const auto& upper=filter_row(qi+1);
    int* coefficients[]={&filter.a,&filter.b,&filter.c};
    for(unsigned i=0;i<3;++i) {
        const int lo=lerp(lower[fi][i],lower[fi+1][i],ft);
        const int hi=lerp(upper[fi][i],upper[fi+1][i],ft);
        const int next=lerp(lo,hi,qt);
        *coefficients[i]=snap?next:ramp(*coefficients[i],next,1);
    }
}

static inline int key_tracking(unsigned step) {
    // A4 is approximately 42.85e6 at 44.1 kHz. Normalize relative
    // octaves, then linearly estimate the log between octave marks.
    constexpr unsigned a4=42852282;
    int octave=0;
    if(!step) return 0;
    while(step>a4*2u) { step>>=1; ++octave; }
    while(step<a4) { step<<=1; --octave; }
    const int fraction=int((step-a4)>>13);
    return clamp(octave*2600+(fraction>>1),-11000,10300);
}

static inline int classical(const Oscillator& o,int shape,unsigned duty) {
    if(shape<10923) {
        const int y=sine_lut(o.phase), z=triangle(o.phase+0x40000000u);
        return lerp(y,z,shape*3);
    }
    if(shape<21846) {
        const int y=triangle(o.phase+0x40000000u), z=o.saw();
        return lerp(y,z,(shape-10923)*3);
    }
    return lerp(o.saw(),o.pulse(duty),(shape-21846)*3);
}
static inline int saturate(int x, int drive) {
    const int gain=x+3*mul(x,drive);
    const int upper=11200, lower=-10000;
    const int knee=gain>upper ? upper+((gain-upper)>>3) :
                   gain<lower ? lower+((gain-lower)>>3) : gain;
    const int colored=lerp(x,clamp(knee,-23800,23800),drive);
    // Preserve subtle lift into the knee, especially for quiet playing.
    return mul(colored,32767-(drive>>2));
}
static inline int nudge(int from,int to) {
    const int diff=to-from;
    return from+((diff+(diff>0?15:0))>>4);
}
static void start(Voice& v,unsigned velocity,unsigned index,unsigned slot,bool fresh) {
    const int prior=fresh?0:v.last_output;
    v.osc[0].phase=0;
    v.osc[1].phase=0x40000000u+(index*0x03750000u);
    v.osc[2].phase=0x90000000u-(index*0x02a00000u);
    v.sub_phase=0;
    v.filter.clear();
    v.contour_hp=v.contour_lp=0;
    v.envelope=600;
    v.env_velocity=11300+int(velocity>127?127:velocity)*163;
    v.fade=64;v.fade_from=prior;
    v.last_output=prior;v.last_step=0;
    v.started=false;v.held=true;
    v.slot=slot;
}

static void process(Voice& v,int* out,const int* words,unsigned step,unsigned mode,Meter& meter) {
    const int shape=unit(words[0]), spread=unit(words[1]), cut=unit(words[2]), drive=unit(words[3]);
    const int contour=unit(words[4]), sub=unit(words[5]), resonance=unit(words[6]);
    const int amount=clamp(words[7],-16384,16383)*2;
    const bool initial=!v.started;
    if(initial) {
        v.shape=shape;v.spread=spread;v.drive=drive;v.sub=sub;v.secondary=contour;
    }
    // A quick struck filter envelope follows the note independently of the
    // instrument’s ADSR, which still owns voice amplitude and release.
    if(v.held && v.envelope<v.env_velocity && v.envelope>0) {
        const int gap=v.env_velocity-v.envelope;
        v.envelope += (gap>>1)+1;
        if(v.envelope>=v.env_velocity) v.held=false;
    } else {
        v.envelope-=((v.envelope+255)>>8)+((v.envelope+63)>>6);
        if(v.envelope<0) v.envelope=0;
    }
    const int track=key_tracking(step);
    const int effective=cut+track+mul(v.envelope,amount);
    set_filter(v.filter,effective,resonance,initial);
    // Feed the highest Q a little less oscillator so the resonant tone has
    // space before the voice's existing state bounds and compensated Drive.
    const int excitation=32768-clamp((resonance-28672)*5,0,20475);
    v.last_step=step;
    v.spread=initial?spread:nudge(v.spread,spread);
    const int width=v.spread;
    // Classic brings in oscillator two as it moves sharp by up to 53 cents.
    // Stacked keeps the symmetric three-saw spread.
    const unsigned detune=((step>>15)*unsigned(mode ? (width>>7)+4 : width>>6))<<1;
    const int second=mul(width,14500);
    const unsigned centre=step;
    v.osc[0].set(mode?centre-detune:centre);
    v.osc[1].set(centre+detune);
    v.osc[2].set(centre);
    v.started=true;
    const int lp_target=clamp(3100+((32767-contour)>>3)+((cut+track)>>2),1400,17600);
    const int hp_target=clamp(350+(((contour-16500)*4681)>>15)+(track>>4),240,4700);
    int peak=0, picked=0;
    for(unsigned i=0;i<64;++i) {
        v.shape=nudge(v.shape,shape);v.drive=nudge(v.drive,drive);
        v.sub=nudge(v.sub,sub);v.secondary=nudge(v.secondary,contour);
        const unsigned duty=27500u+(unsigned(v.shape)*19u>>5);
        int oscillator;
        if(mode==0) {
            oscillator=mul(classical(v.osc[0],v.shape,duty),27600-second);
            if(second) oscillator+=mul(classical(v.osc[1],clamp(v.shape-3600,0,32767),65535u-duty),second);
        }
        else {
            const int center=16400-(v.shape>>2);
            const int outer=(32768-center)>>1;
            oscillator=mul(v.osc[0].saw(),outer)+mul(v.osc[1].saw(),outer)+
                       mul(v.osc[2].saw(),center);
        }
        oscillator=mul(oscillator,26600)+mul(sine_lut(v.sub_phase),v.sub>>2);
        const int filtered=v.filter.tick(mul(oscillator,excitation));
        const int driven=saturate(filtered,v.drive);
        v.contour_lp+=mul(driven-v.contour_lp,lp_target);
        v.contour_hp+=mul(driven-v.contour_hp,hp_target);
        const int lp=v.secondary<16384 ?
            clamp(v.secondary*4,0,32767)-clamp((v.secondary-8192)*4,0,32767):0;
        const int hp=clamp((v.secondary-16384)*2,0,32767);
        int sample=mul(lerp(driven,v.contour_lp,lp)-mul(v.contour_hp,hp),4860);
        if(v.fade) sample=lerp(sample,v.fade_from,int(v.fade--)*511);
        v.last_output=sample;
        out[2*i]=out[2*i+1]=sample*65536;
        const int amplitude=sample<0?-sample:sample;
        const int distortion=filtered-driven;
        const int difference=distortion<0?-distortion:distortion;
        if(amplitude>peak) peak=amplitude;
        if(difference>picked) picked=difference;
        v.osc[0].phase+=v.osc[0].step;
        v.osc[1].phase+=v.osc[1].step;
        v.osc[2].phase+=v.osc[2].step;
        v.sub_phase+=step>>1;
    }
    meter={unsigned(peak),unsigned(picked),unsigned(v.envelope),v.osc[0].phase};
}
}
