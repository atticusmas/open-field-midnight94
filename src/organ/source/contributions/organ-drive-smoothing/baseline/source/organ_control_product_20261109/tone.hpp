#pragma once
#include "candidate_fixed.hpp"

// Constant-pitch Open-Field block adapter for the approved dry Organ renderer.
// The 256-word output is used as temporary storage before stereo duplication.
namespace organ_fast {
using organ_fixed::control;
// BF707 has a full 32-by-32 product in one instruction. Retain both
// halves so each Q15 product rounds towards negative infinity exactly.
__attribute__((always_inline)) inline int product_q15(int a,int b){
#if defined(__bfin__) || defined(__BFIN__)
    unsigned lo,hi;
    asm("(R1:0) = %2 * %3 (IS,NS); %0 = ALIGN16(R1,R0);" : "=q0"(lo),"=q1"(hi) : "d"(a),"d"(b*2) : "ASTAT");
    return int(lo);
#else
    return organ_fixed::mul(a,b);
#endif
}
using organ_fixed::one;

inline const int16_t* row_at(const int16_t* rows, unsigned row) {
    return rows + (row << 9);
}

struct Group {
    int weight, target;
    const int16_t* a;
    const int16_t* b;
    int fraction;
};

struct Voice {
    Group groups[18];
    unsigned phase, vibrato, seed;
    unsigned last_step, ready_tables;
    unsigned last_lower, last_upper, last_character;
    bool registered;
    int click, percussion, low, high, grit_smooth, perc_smooth, vibe_smooth;
    int harmonic, harmonic_target;
    unsigned age;
};

inline void initialize(Voice& v) {
    for(auto& g:v.groups){g.weight=0;g.target=0;}
    v.phase=0;v.vibrato=0;v.last_step=0;v.ready_tables=0;v.registered=false;
    v.click=0;v.percussion=0;v.low=0;v.high=0;v.age=0;
    v.harmonic=0;v.harmonic_target=0;v.vibe_smooth=0;
    const organ::Controls defaults{};
    v.grit_smooth=control(defaults.value[organ::GRIT])*256;
    v.perc_smooth=control(defaults.value[organ::PERC])*256;
    v.seed=1;
}
inline void start(Voice& v) {
    for(auto& g:v.groups) { g.weight=0; g.target=0; }
    v.phase=0; v.registered=false; v.seed=1;
    v.click=one; v.percussion=one; v.low=one; v.high=one; v.age=0;
    v.harmonic=0; v.harmonic_target=0;
}
inline void registration(Voice& v,unsigned step,const organ::Controls& c,const int16_t* rows) {
    const auto* k=c.value;
    const unsigned model=k[organ::TYPE];
    const unsigned lower=(unsigned(k[1])<<16)|k[0];
    const unsigned upper=(model<<16)|k[2];
    const unsigned character_word=k[organ::VIBE];
    if(v.registered && v.last_step==step && v.last_lower==lower &&
       v.last_upper==upper && v.last_character==character_word)return;
    v.last_lower=lower;v.last_upper=upper;v.last_character=character_word;
    if(!v.registered || v.last_step!=step)v.ready_tables=0;
    v.last_step=step; v.registered=true;
    const int character=control(k[organ::VIBE]);
    const unsigned low=(k[0]*unsigned(37683-product_q15(9830,character)))>>15;
    const unsigned high=(k[2]*unsigned(18022+product_q15(24576,character)))>>15;
    const int gain_control[]={control(low>32767?32767:low),control(k[1]),control(high>32767?32767:high)};
    int gains[3];
    for(unsigned i=0;i<3;++i) gains[i]=product_q15(gain_control[i],gain_control[i]);
    for(unsigned i=0;i<18;++i) {
        auto& g=v.groups[i];
        const unsigned first=model*3;
        g.target=i>=first && i<first+3?gains[i-first]*256:0;
        if((!g.target && !g.weight) || (v.ready_tables & (1u<<i)))continue;
        v.ready_tables|=1u<<i;
        const auto* knots=organ_tables::knots[i];
        const unsigned count=organ_tables::counts[i];
        unsigned j=0;
        while(j+1<count && step>=knots[j+1].increment)++j;
        const auto& lower=knots[j];
        g.a=row_at(rows,lower.wave);
        g.b=g.a;
        unsigned fraction=0;
        if(j+1<count){
            g.b=row_at(rows,knots[j+1].wave);
            fraction=(((step-lower.increment)>>lower.shift)*lower.multiplier)>>16;
        }
        if(fraction>=32768){g.a=g.b;fraction=0;}
        g.fraction=fraction;
    }
    const unsigned freq=step>0x7851eb85u/2?0x7851eb85u:step*2;
    const int fade=freq<=0x6b851eb8u?32768:freq>=0x7851eb85u?0:int(((0x7851eb85u-freq)*20u)>>17);
    int target=0;
    for(unsigned j=0;j<3;++j)target+=product_q15(organ_fixed::registration[model][j][2],gains[j]);
    v.harmonic_target=product_q15(target,fade);
}

inline int lookup(const int16_t* row,unsigned index,int fraction,int sign) {
    const int left=row[index],right=row[index+1];
    // Adjacent entries differ by at most 1,039 in the authored 205 tables.
    const int wave=left+((int(int16_t(right-left))*int(int16_t(fraction)))>>15);
    return (wave^sign)-sign;
}

inline int dual_wave(const int16_t* a,const int16_t* b,unsigned index,int f,int sign,int band){
#if defined(__bfin__) || defined(__BFIN__)
    const int a0=a[index],b0=b[index],a1=a[index+1],b1=b[index+1];
    int bases,adjacent;
    asm("%0 = PACK(%1.L,%2.L);" : "=d"(bases) : "d"(b0),"d"(a0));
    asm("%0 = PACK(%1.L,%2.L);" : "=d"(adjacent) : "d"(b1),"d"(a1));
    asm("%0 = %0 -|- %1; %0.H = %0.H * %2.L, %0.L = %0.L * %2.L (T); %0 = %0 +|+ %1;"
        : "+&d"(adjacent) : "d"(bases),"d"(f) : "ASTAT");
    const int signed_pair=adjacent^sign;
    const int first=int(int16_t(signed_pair));
    const int second=signed_pair>>16;
    return (first-sign)*256+(((second-first)*band)>>7);
#else
    const int first=lookup(a,index,f,sign);
    return first*256+(((lookup(b,index,f,sign)-first)*band)>>7);
#endif
}

// One drawbar group added into out[0..63]: its gain a sample in gain_of[] (Q15).
#if defined(__bfin__) || defined(__BFIN__)
// group_dual.s: the interpolated group's loop by hand (the compiled one spilled).
extern "C" void organ_group_dual(int* scratch,const int16_t* a,const int16_t* b,int band,const int* gain,int step);
extern "C" void organ_group_single(int* scratch,const int16_t* a,const int* gain,int step);
#endif
template<bool dual> inline void group_sum(const int16_t* __restrict a,const int16_t* __restrict b,int band,
                                          const int* __restrict gain_of,int gain,int* __restrict scratch) {
#if defined(__bfin__) || defined(__BFIN__)
    if(dual){
        if(gain_of)organ_group_dual(scratch,a,b,band,gain_of,4);
        else organ_group_dual(scratch,a,b,band,&gain,0);
    } else {
        if(gain_of)organ_group_single(scratch,a,gain_of,4);
        else organ_group_single(scratch,a,&gain,0);
    }
    return;
#endif
    const int* __restrict index_of=scratch+64;
    const int* __restrict fraction_of=scratch+128;
    for(unsigned i=0;i<64;++i){
        const unsigned index=unsigned(index_of[i]);
        const int fraction=fraction_of[i],sign=fraction>>16;
        const int g=gain_of?gain_of[i]:gain;
        if(dual) scratch[i]+=product_q15(dual_wave(a,b,index,fraction,sign,band),g);
        else scratch[i]+=(lookup(a,index,fraction,sign)*g)>>7;
    }
}
template<bool dual,bool fading> inline void group(Voice& __restrict v,unsigned number,int* __restrict scratch) {
    auto& g=v.groups[number];
    const int target=g.target;
    int weight=g.weight;
    if(!fading && weight==target){
        // A settled drawbar: the ease below leaves the weight exactly where it
        // is (a zero difference steps by zero), so its gain is one constant.
        group_sum<dual>(g.a,g.b,g.fraction,nullptr,weight>>8,scratch);
        return;
    }
    // A moving drawbar: its 64 gains first, then the same sum. Weights stay
    // in [0, one], where weight - ceil(weight*98/32768) is exactly
    // product_q15(weight,32670) (checked for every weight up to 2^25).
    int gain_of[64];
    for(unsigned i=0;i<64;++i){
        if(fading) {
            weight-=(weight*98+32767)>>15;
        } else {
            const int d=target-weight;
            weight+=((d*98)>>15)+int(unsigned(d-1)<334u);
        }
        gain_of[i]=weight>>8;
    }
    group_sum<dual>(g.a,g.b,g.fraction,gain_of,0,scratch);
    g.weight=weight;
}

template<unsigned amount> inline int decay_positive(int x) {
    // For x>=1 the decrement is at most x. Zero must stay zero.
    return x ? x-(amount<=255?int((x*amount)>>15):product_q15(x,amount))-1 : 0;
}
inline int ease33(int x,int target){
    const int d=target-x;
    return x+((d*33)>>15)+int(unsigned(d-1)<992u);
}
// 64 samples of a decay that nothing hears (zero stays zero).
template<unsigned amount> inline int decay_block(int x){
    for(unsigned i=0;i<64;++i)x=decay_positive<amount>(x);
    return x;
}
// The continuous percussion with its Perc settled: 64 samples added to out.
// A level that reaches zero adds exactly zero from then on.
template<unsigned amount,unsigned partial> inline int percussion_sum(int* __restrict out,const unsigned* __restrict phase_of,int level,int perc){
    for(unsigned i=0;i<64;++i){
        out[i]+=product_q15(product_q15(product_q15(level,perc),6554),organ_fixed::sine(phase_of[i]*partial));
        level=decay_positive<amount>(level);
    }
    return level;
}
// One keyed partial: its gain, the attack of its first `attack` samples, and its decay.
template<unsigned amount,unsigned partial,unsigned attack,int slope> inline int keyed_sum(int* __restrict out,const unsigned* __restrict phase_of,int level,int gain,unsigned age0){
    for(unsigned i=0;i<64;++i){
        if(level){
            int amp=product_q15(level,gain);
            const unsigned age=age0+i;
            if(age<attack)amp=product_q15(amp,int(age*slope));
            out[i]+=product_q15(amp,organ_fixed::sine(phase_of[i]*partial));
        }
        level=decay_positive<amount>(level);
    }
    return level;
}
// The voice's dry signal for one block. On return out[192..255] holds the 64
// dry samples (Q31, before the drive and the cabinet); out[0..191] is scratch.
// The voice's state is read into locals and stored once: the stores into out
// could otherwise alias it, which kept every word in memory in each sample.
// A part whose state has settled (every ease at its goal, every decay at zero)
// runs a shorter loop that gives exactly the same numbers.
inline bool render(Voice& __restrict v,int* __restrict out,unsigned step,const organ::Controls& __restrict c,
                   const int16_t* rows) {
    if(!out) return false;
    const unsigned model=c.value[organ::TYPE],percussion=c.value[organ::PERC];
    if(model>5){
        volatile int* cleared=out;
        for(unsigned i=0;i<256;++i)cleared[i]=0;
        return false;
    }
    registration(v,step,c,rows);
    const int grit_goal=control(c.value[organ::GRIT])*256,perc_goal=control(percussion)*256;
    const unsigned vibe_raw=c.value[organ::VIBE];
    const int vibe_goal=vibe_raw<=16384?0:vibe_raw>=32767?one:int(vibe_raw-16384)*512;
    const bool keyed=percussion==10922 || percussion==21845 || percussion==32767;
    const bool low_on=keyed && percussion!=21845 && step<0x1e000000u;
    const bool high_on=keyed && percussion!=10922 && step<0x14000000u;
    const int low_gain=percussion==32767?2949:4915,high_gain=percussion==32767?3277:5243;
    int* __restrict index_of=out+64;
    int* __restrict fraction_of=out+128;
    unsigned* __restrict phase_of=reinterpret_cast<unsigned*>(out+192);
    {
        unsigned phase=v.phase,vibrato=v.vibrato;
        int vibe_smooth=v.vibe_smooth;
        if(vibe_smooth==vibe_goal && !(vibe_smooth>>8)){
            // Vibrato settled at zero depth: a fixed step.
            for(unsigned i=0;i<64;++i){
                const unsigned p=phase;
                const int sign=int(p)>>31;
                const unsigned folded=(p^unsigned(sign))-unsigned(sign);
                index_of[i]=int((folded>>22)&511u);
                fraction_of[i]=int(((folded>>7)&32767u) | (unsigned(sign)<<16));
                phase_of[i]=p;
                phase+=step;
            }
            vibrato+=518975u*64u;
        } else {
            for(unsigned i=0;i<64;++i){
                const unsigned p=phase;
                const int sign=int(p)>>31;
                const unsigned folded=(p^unsigned(sign))-unsigned(sign);
                // Exact half-cycle falls back to the zero at the start of every row.
                index_of[i]=int((folded>>22)&511u);
                fraction_of[i]=int(((folded>>7)&32767u) | (unsigned(sign)<<16));
                phase_of[i]=p;
                vibe_smooth=ease33(vibe_smooth,vibe_goal);
                const int vibe=vibe_smooth>>8;
                if(vibe){
                    const int depth=product_q15(product_q15(20972,organ_fixed::sine(vibrato)),vibe);
                    phase+=step+unsigned(product_q15(int(step),depth)>>8);
                } else phase+=step;
                vibrato+=518975u;
            }
        }
        v.phase=phase;v.vibrato=vibrato;v.vibe_smooth=vibe_smooth;
    }
    {
        // The key click and the grit's seventh harmonic.
        int grit_smooth=v.grit_smooth,harmonic=v.harmonic,click=v.click;
        unsigned seed=v.seed;
        const int harmonic_target=v.harmonic_target;
        if(!click && grit_smooth==grit_goal && harmonic==harmonic_target){
            // Settled: only the harmonic can sound, at a fixed level.
            const int grit=grit_smooth>>8;
            if(harmonic && grit){
                const int level=product_q15(product_q15(harmonic,grit),590);
                for(unsigned i=0;i<64;++i)out[i]=product_q15(level,organ_fixed::sine(phase_of[i]*7u));
            } else {
                // Volatile, so that the compiler does not call memset.
                volatile int* cleared=out;
                for(unsigned i=0;i<64;++i)cleared[i]=0;
            }
        } else {
            const int click_gain=model==0?2949:1802;
            for(unsigned i=0;i<64;++i){
                grit_smooth=ease33(grit_smooth,grit_goal);
                const int grit=grit_smooth>>8;
                const int hd=harmonic_target-harmonic;
                const int hs=product_q15(hd,98);
                harmonic+=hs+int(unsigned(hd-1)<334u);
                int sum=0;
                if(click) {
                    seed=seed*1664525u+1013904223u;
                    sum=product_q15(product_q15(product_q15(click,grit),click_gain),int(seed>>16)-32768);
                    click=decay_positive<819>(click);
                }
                if(harmonic && grit)sum+=product_q15(product_q15(product_q15(harmonic,grit),590),organ_fixed::sine(phase_of[i]*7u));
                out[i]=sum;
            }
        }
        v.grit_smooth=grit_smooth;v.harmonic=harmonic;v.click=click;v.seed=seed;
    }
    {
        // The continuous percussion (Perc away from its three click positions).
        int perc_smooth=v.perc_smooth,level=v.percussion;
        if(perc_smooth==perc_goal){
            const int perc=keyed?0:perc_smooth>>8;
            if(!level){
                // Decayed to zero: it stays there.
            } else if(perc<16384){
                if(perc && step<0x1e000000u)level=percussion_sum<6,4>(out,phase_of,level,perc);
                else level=decay_block<6>(level);
            } else {
                if(step<0x14000000u)level=percussion_sum<11,6>(out,phase_of,level,perc);
                else level=decay_block<11>(level);
            }
        } else {
            for(unsigned i=0;i<64;++i){
                const unsigned p=phase_of[i];
                perc_smooth=ease33(perc_smooth,perc_goal);
                const int perc=keyed?0:perc_smooth>>8;
                const unsigned partial=perc<16384?4:6;
                if(perc && level && step<(partial==4?0x1e000000u:0x14000000u))
                    out[i]+=product_q15(product_q15(product_q15(level,perc),6554),organ_fixed::sine(p*partial));
                level=perc<16384?decay_positive<6>(level):decay_positive<11>(level);
            }
        }
        v.perc_smooth=perc_smooth;v.percussion=level;
    }
    // The keyed percussion's two partials, each decaying from the note's start.
    if(v.low)v.low=low_on?keyed_sum<6,4,256,128>(out,phase_of,v.low,low_gain,v.age):decay_block<6>(v.low);
    if(v.high)v.high=high_on?keyed_sum<11,6,64,512>(out,phase_of,v.high,high_gain,v.age):decay_block<11>(v.high);
    if(v.age<256)v.age+=64;
    for(unsigned j=0;j<18;++j)if(v.groups[j].weight || v.groups[j].target){
        const auto& g=v.groups[j];
        const bool interpolated=g.a!=g.b && g.fraction;
        if((!interpolated && g.a==row_at(rows,5)) || (!g.target && g.weight<256)){
            // Row 5 is silent throughout the authored table. A sub-Q15
            // fading weight also contributes exactly zero and falls one
            // Q23 unit per sample for the remainder of its lifetime.
            int w=g.weight;
            if(!g.target && w<256)w=w>64?w-64:0;
            else if(!g.target) {
                for(unsigned k=0;k<64;++k)w=product_q15(w,32670);
            } else {
                for(unsigned k=0;k<64;++k){
                    const int delta=g.target-w;
                    w=g.target+product_q15(-delta,32670)+int(unsigned(delta-1)<334u);
                }
            }
            v.groups[j].weight=w;
        } else if(!g.target){
            if(interpolated)group<true,true>(v,j,out);
            else group<false,true>(v,j,out);
        } else {
            if(interpolated)group<true,false>(v,j,out);
            else group<false,false>(v,j,out);
        }
    }
    for(unsigned i=0;i<64;++i)
        out[192+i]=organ_fixed::clamp(product_q15(out[i],5243),-one,one-1)*256;
    return true;
}
}
