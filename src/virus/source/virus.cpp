#include "build_r6e_card.h"
#include "../../common/panel_turns.hpp"
#include "virus_dsp.hpp"

extern "C" const Op1fCard op1f_card_virus OP1F_NAMED("op1f_card_virus");

namespace {
using namespace virus_dsp;
constexpr unsigned mold=OP1F_COLOUR(98,169,133);
constexpr unsigned inner=OP1F_COLOUR(171,208,158);
constexpr unsigned dim=OP1F_COLOUR(63,112,100);
constexpr unsigned hot=OP1F_COLOUR(210,112,64);
static volatile unsigned pixels[8], life[8];
static volatile unsigned shown_slot=8, flags, clicks;
static volatile unsigned oscillator_mode[8];
static unsigned loaded_modes=255;

static unsigned virus_mode(unsigned slot) {
    return slot<8 ? oscillator_mode[slot] : 0;
}
static unsigned virus_set_mode(unsigned slot,unsigned mode) {
    oscillator_mode[slot]=mode;
    return mode;
}
static unsigned last_clicks;
static void* doc;
static void* shift_tabs;
static void* main_labels[4];
static void* drive_value;
static void* env_needle;
static field_ui::PanelTurns turns;
static bool added, tried, prior_shift;
static int prior_mode=-1;
static int prior_env=-32768;
static int screen[4]={-1,-1,-1,-1};
static const char* const names[4]={"shape","spread","cutoff","drive"};
static const char* const shifted[4]={"contour","sub","resonance","filter env"};
static const char* const modes[2]={"classic","stacked"};

static void attach() {
    if(!tried) {
        tried=true;
        doc=op1f_picture(&op1f_card_virus,"virus.svg");
        if(!doc) return;
        shift_tabs=op1f_node(doc,"shift");
        drive_value=op1f_node(doc,"value3");
        env_needle=op1f_node(doc,"envNeedle");
        field_ui::show(shift_tabs,false);
        for(unsigned n=0;n<4;++n) {
            char l[]="l0",s[]="s0",m[]="main0";
            l[1]=s[1]=m[4]=char('0'+n);
            main_labels[n]=op1f_node(doc,m);
            op1f_text_set(doc,l,names[n],0,n<2?OP1F_LEFT:OP1F_RIGHT);
            field_ui::text(doc,s,shifted[n]);
        }
    }
    if(doc && !added) added=op1f_page_stand_in(&op1f_card_virus,0,doc)!=0;
}

static void show_envelope(int value) {
    if (!env_needle || value == prior_env) return;
    // The authored needle points up at zero. Both ends are 75 degrees away.
    const unsigned phase = unsigned(clamp(value,-16384,16383) * 54613);
    const int sin_q10 = (sine_lut(phase) + 16) >> 5;
    const int cos_q10 = (sine_lut(phase + 0x40000000u) + 16) >> 5;
    const int matrix[] = {cos_q10,sin_q10,0,-sin_q10,cos_q10,0,0,0,1024};
    op1f_move(env_needle,matrix);
    prior_env=value;
}

static void colony(void* canvas,int x,int y,int radius,int sides,int rough,
                   unsigned rotation,unsigned rim,int squash) {
    const unsigned inc=sides==12?0x15555555u:0x0ccccccdu;
    int prev_x=0,prev_y=0;
    for(int k=0;k<=sides;++k) {
        const unsigned phase=unsigned(k)*inc;
        const int accent=mul(rough,sine_lut(phase*5u+rotation));
        const int offset=mul(rough>>1,sine_lut(phase*3u-rotation));
        const int r=radius+accent+offset;
        const int nx=x+mul(r,sine_lut(phase+0x40000000u));
        const int ny=y+mul((r*squash)>>5,sine_lut(phase));
        if(k) op1f_paint_line(canvas,prev_x,prev_y,nx,ny,2,rim);
        prev_x=nx;prev_y=ny;
    }
}
static void scene(void* c,const int* v,unsigned mode,unsigned signal) {
    const unsigned audio=signal&63u, drive=(signal>>6)&63u, env=(signal>>12)&63u;
    const unsigned phase=(signal>>18)<<18;
    const int spread=unit(v[1]), shape=unit(v[0]), cut=unit(v[2]);
    const int separation=12+mul(53,spread);
    const int radius=22+mul(26,cut)+int(divide(audio,7));
    const int rough=2+mul(7,shape)+int(divide(env,13));
    const unsigned rim=drive>21 ? hot : audio>16 ? inner : mold;
    if(spread>2300) {
        colony(c,240-separation,113+int(divide(audio,12)),18+int(divide(audio,11)),12,rough>>1,
               phase+0x55555555u,dim,26);
        if(mode) colony(c,240+separation,110-int(divide(audio,12u)),20+int(divide(audio,11)),12,
                        rough>>1,phase+0xaaaaaaaau,dim,22);
    }
    colony(c,240+(mode?0:int(divide(unsigned(separation),9))),110,radius,20,rough,phase,rim,24);
    const int core=8+int(divide(audio,13));
    colony(c,237,111,core,12,2,phase,inner,24);
    const int aperture=104-mul(53,32767-cut);
    op1f_paint_line(c,240-aperture,146,240-aperture,155,1,field_ui::grey);
    op1f_paint_line(c,240+aperture,146,240+aperture,155,1,field_ui::grey);
    if(drive>3) {
        const int span=25+drive;
        op1f_paint_line(c,240-span,157,240+span,157,1,drive>21?hot:dim);
    }
}
}

extern "C" void virus_render(const Op1fVoiceBlock*) OP1F_NAMED("virus_render");
extern "C" void virus_render(const Op1fVoiceBlock* b) {
    if(!b || !b->out) return;
    if(b->bytes<52 || b->rate!=88200 || b->frames!=128 || !b->values || !b->state || !b->step) {
        for(unsigned k=0;k<b->frames;++k)b->out[k]=0;
        return;
    }
    auto& v=*static_cast<Voice*>(b->state);
    const bool fresh=(b->events&OP1F_VOICE_FRESH)!=0;
    if(fresh) v.active=false;
    if(b->events&OP1F_VOICE_BEGINS) {
        start(v,unsigned(b->velocity)>>24,b->voice,b->slot,fresh || !v.active);
        v.active=true;
    }
    if(!v.active) {
        for(unsigned k=0;k<b->frames;++k)b->out[k]=0;
        return;
    }
    if(b->events&OP1F_VOICE_ENDS) v.held=false;
    Meter m{};
    const unsigned step=b->step<=0x3fffffffu?b->step*2u:0x7fffffffu;
    process(v,b->out,b->values,step,virus_mode(b->slot),m);
    if(b->slot<8) {
        pixels[b->slot]=unsigned(clamp(int(m.energy)>>5,0,63)) |
                        (unsigned(clamp(int(m.edge)>>7,0,63))<<6) |
                        (unsigned(clamp(int(m.envelope)>>9,0,63))<<12) |
                        (m.phase&0xfffc0000u);
        ++life[b->slot];
    }
}
extern "C" void virus_shown(unsigned,unsigned) OP1F_NAMED("virus_shown");
extern "C" void virus_shown(unsigned slot,unsigned state) {
    if(slot!=shown_slot || !field_ui::active(state)) last_clicks=clicks;
    shown_slot=slot;flags=state;
    turns.shown(slot,state);
}

extern "C" int virus_input(const Op1fInput*) OP1F_NAMED("virus_input");
extern "C" int virus_input(const Op1fInput* e) {
    if(!e || !e->mine || !field_ui::active(flags) || e->thread!=OP1F_KEY_THREAD) return 0;
    if(e->what==OP1F_TURN && e->key<4) {
        const unsigned lane=e->key+(e->shift?4:0);
        return lane==7 ? turns.take(*e,lane,-16384,16383) : turns.take(*e,lane);
    }
    if (e->key!=54 || e->shift) return 0;
    if(e->what==OP1F_UP) return 1;
    if(e->what!=OP1F_DOWN) return 0;
    ++clicks;
    return 1;
}
extern "C" void virus_frame(const Op1fFrame*) OP1F_NAMED("virus_frame");
extern "C" void virus_frame(const Op1fFrame* f) {
    if(!f || f->disk) return;
    const unsigned bits=loaded_modes;
    loaded_modes=0;
    for(unsigned slot=0;slot<8;++slot) if(bits&(1u<<slot)) {
        char code[4];
        const int n=op1f_value_get(&op1f_card_virus,OP1F_KEEP_SYNTH,slot,"virus_stack",code,sizeof code);
        virus_set_mode(slot,n==1 && code[0]=='1');
    }
    attach();
    const unsigned slot=shown_slot;
    if(slot>=8 || f->page!=&op1f_card_virus || !(flags&OP1F_SHOWN_UP)) return;
    if(field_ui::active(flags)) turns.apply(&op1f_card_virus,slot);
    int v[8];
    for(unsigned n=0;n<8;++n)
        if(op1f_param_heard(&op1f_card_virus,0,slot,n,&v[n])!=0) return;
    // Read the mode from its kept member; all eight stock lanes are sound controls.
    unsigned mode=virus_mode(slot);
    if(field_ui::active(flags)) {
        const unsigned pending=clicks;
        if((pending-last_clicks)&1u) {
            if(op1f_value_set(&op1f_card_virus,OP1F_KEEP_SYNTH,slot,"virus_stack",mode?"0":"1")==0)
                mode=virus_set_mode(slot,mode^1u);
        }
        last_clicks=pending;
    }
    if(!doc) return;
    const bool shift=f->shift!=0;
    if(shift!=prior_shift) {
        field_ui::show(shift_tabs,shift);
        for(auto* label:main_labels) field_ui::show(label,!shift);
        field_ui::show(drive_value,!shift);
        prior_shift=shift;
    }
    if(prior_mode!=int(mode)) { field_ui::text(doc,"mode",modes[mode]);prior_mode=int(mode); }
    if (shift) show_envelope(v[7]);
    for(unsigned n=0;n<(shift?3u:4u);++n) {
        const int value=v[shift?n+4:n];
        char anchor[]="v0";
        anchor[1]=char('0'+n);
        const int shown=int(field_ui::percent(value));
        if(shown==screen[n])continue;
        if(field_ui::number(doc,anchor,value,n<2)) screen[n]=shown;
    }
    if(!f->canvas) return;
    static unsigned count[8], tick[8];
    const unsigned steps=life[slot];
    if(steps!=count[slot]) { count[slot]=steps;tick[slot]=f->ms; }
    const unsigned signal=f->ms-tick[slot]<110 ? pixels[slot] : 0;
    scene(f->canvas,v,mode,signal);
    if(flags&OP1F_SHOWN_OFF) op1f_paint_text(f->canvas,168,149,"switched off",hot,2);
}

extern "C" void virus_changed(unsigned,unsigned,unsigned) OP1F_NAMED("virus_changed");
extern "C" void virus_changed(unsigned where,unsigned slot,unsigned how) {
    if(where==OP1F_KEEP_SYNTH && slot<8 && how!=OP1F_KEPT_SAVED) loaded_modes|=1u<<slot;
}
