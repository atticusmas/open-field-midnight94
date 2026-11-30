#include "build_r6e_card.h"
#include "../../common/panel_turns.hpp"

extern "C" const Op1fCard op1f_card_orbit OP1F_NAMED("op1f_card_orbit");

namespace {
using namespace field_dsp;
constexpr unsigned places = OP1F_PLACE_HOSTED + 64;
constexpr unsigned ring_size = 2048;
constexpr unsigned ring_mask = ring_size - 1;
constexpr unsigned velvet = 25u | (35u << 7) | (66u << 14);
constexpr char key[] = "orbit_motion";
static volatile unsigned settings[places]; // packed settings + 1; zero selects Velvet
static volatile unsigned motion[places][3]; // two 10-bit normalized orbital coordinates and 7-bit signal
static int dirty[places];
static bool started;

struct OrbitState {
    short delay[2][ring_size];
    unsigned phase[3], head, history, magic;
    int tone[2], step, depth, lag, drift, space, mix, shade, wave[3];
};
static_assert(sizeof(OrbitState) <= 8268, "Orbit working memory");

static int as_setting(unsigned word,unsigned n) { return int((word >> (7*n)) & 127u); }
static unsigned setting(unsigned place) {
    return place<places && settings[place] ? settings[place]-1u : velvet;
}
static unsigned kept_where(unsigned place) {
    return place<8 ? OP1F_KEEP_SYNTH : place<16 ? OP1F_KEEP_DRUM :
           place==16 ? unsigned(OP1F_KEEP_MASTER) : unsigned(OP1F_KEEP_HOSTED);
}
static unsigned kept_which(unsigned place) { return place<16 ? (place&7u) : place==16 ? 0u : place-32; }
static void read_setting(unsigned place) {
    char text[12];
    const int n=op1f_value_get(&op1f_card_orbit,kept_where(place),kept_which(place),key,text,sizeof text);
    unsigned code=0;
    if (n<1 || n>8) { settings[place]=0; return; }
    for(int i=0;i<n;++i) {
        if(text[i]<'0' || text[i]>'9') { settings[place]=0; return; }
        code=code*10u+unsigned(text[i]-'0');
    }
    settings[place]=code<(3u<<21) && as_setting(code,0)<=99 &&
        as_setting(code,1)<=99 && as_setting(code,2)<=99 ? code+1 : 0;
}
static bool save_setting(unsigned place,unsigned value) {
    char text[12];
    unsigned at=sizeof text-1;
    text[at]=0;
    do {
        const unsigned digit=value/10;
        text[--at]=char('0'+value-10*digit);
        value=digit;
    } while(value);
    return op1f_value_set(&op1f_card_orbit,kept_where(place),kept_which(place),key,text+at)==0;
}
static int shape(unsigned p,unsigned mode) {
    if (mode==0) return sine(p);
    if (mode==1) return triangle(p);
    // Slip holds the close side of the orbit before turning quickly.
    const int x=triangle(p);
    const int curved=mul(x,x);
    return clamp(x + ((curved-11300)>>1),-32767,32767);
}
static int tap(const OrbitState& s,unsigned ch,int delay) {
    const unsigned distance=unsigned(clamp(delay,512,523520));
    const unsigned n=distance>>8;
    if (n>=s.history) return 0;
    const unsigned a=(s.head-n)&ring_mask;
    const int l=s.delay[ch][a],r=s.delay[ch][(a-1u)&ring_mask];
    return l+((r-l)*int(distance&255u)>>8);
}
static int step_toward(int from,int to) {
    const int d=to-from;
    return from+((d+(d>0?127:0))>>7);
}

static void* doc;
static void* shift_group;
static void* main_labels[4];
static void* off_group;
static bool off_visible;
static void* satellites[3];
static void* halo[3];
static void* mode_icons[3];
static unsigned last_motion[3];
static bool attached, attempted, prior_shift;
static volatile unsigned shown_place=places, shown_flags;
static field_ui::Gestures gestures;
static field_ui::PanelTurns turns;
static int turn_rest[4];
static const char* const labels[4]={"speed","drift","space","mix"};
static const char* const mode_ids[3]={"orbitSine","orbitTriangle","orbitSlip"};
static const char* const names[4]={"v0","v1","v2","v3"};
static int presented[4]={-1,-1,-1,-1};
static int presented_mode=-1;

static void attach() {
    if(!attempted) {
        attempted=true;
        doc=op1f_picture(&op1f_card_orbit,"orbit_off.svg");
        if(doc) off_group=op1f_node(doc,"stockFxOff");
        else {
            doc=op1f_picture(&op1f_card_orbit,"orbit.svg");
            if(doc) {
                off_group=op1f_node(doc,"fxOff");
                field_ui::text(doc,"fxOffText","fx off");
            }
        }
        if(!doc) return;
        field_ui::show(off_group,false);
        shift_group=op1f_node(doc,"shift");
        field_ui::show(shift_group,false);
        char node[]="sat0";
        char ring[]="halo0";
        for(unsigned i=0;i<3;++i) {
            node[3]=ring[4]=char('0'+i);
            satellites[i]=op1f_node(doc,node);
            halo[i]=op1f_node(doc,ring);
            field_ui::show(halo[i],false);
        }
        field_ui::text(doc,"s0","depth");
        field_ui::text(doc,"s2","lag");
        field_ui::text(doc,"s3","tone");
        for(unsigned i=0;i<4;++i) {
            char label[]="l0";
            char main[]="main0";
            label[1]=char('0'+i);
            main[4]=label[1];
            if(i!=1) main_labels[i]=op1f_node(doc,main);
            op1f_text_set(doc,label,labels[i],0,i<2?OP1F_LEFT:OP1F_RIGHT);
        }
        const int width=op1f_text_width(doc,"l0");
        const int x=13+(width>0?width:42)+7;
        const int matrix[]={1024,0,0,0,1024,0,x*1024,0,1024};
        for(unsigned i=0;i<3;++i) {
            mode_icons[i]=op1f_node(doc,mode_ids[i]);
            if(mode_icons[i]) op1f_move(mode_icons[i],matrix);
        }
    }
    if(doc && !attached) attached=op1f_page_stand_in(&op1f_card_orbit,0,doc)!=0;
}
static void apply(unsigned place) {
    field_ui::Gesture g{};
    while(gestures.pop(g)) {
        unsigned code=setting(place), next=code;
        if(g.lane==4) {
            const unsigned mode=(code>>21) + 1u;
            next=(code&((1u<<21)-1u)) | ((mode<3?mode:0u)<<21);
        }
        else {
            const unsigned lane=g.lane==0?0:g.lane-1;
            const int steps=field_ui::detents(g.delta,turn_rest[g.lane]);
            const unsigned n=unsigned(clamp(as_setting(code,lane)+steps,0,99));
            next=(code & ~(127u<<(lane*7u))) | (n<<(lane*7u));
        }
        if(next!=code && save_setting(place,next)) settings[place]=next+1u;
    }
}
}

extern "C" void orbit_changed(unsigned where,unsigned which,unsigned how) OP1F_NAMED("orbit_changed");
extern "C" void orbit_changed(unsigned where,unsigned which,unsigned how) {
    if(how==OP1F_KEPT_SAVED) return;
    unsigned place=places;
    if(where==OP1F_KEEP_SYNTH && which<8) place=which;
    if(where==OP1F_KEEP_DRUM && which<8) place=8+which;
    if(where==OP1F_KEEP_MASTER) place=16;
    if(where==OP1F_KEEP_HOSTED && which<64) place=32+which;
    if(place<places) dirty[place]=1;
}

extern "C" void orbit_reset(unsigned,void*) OP1F_NAMED("orbit_reset");
extern "C" void orbit_reset(unsigned place,void* data) {
    if(data) static_cast<OrbitState*>(data)->magic=0;
    if(place<places) {
        for(unsigned i=0;i<3;++i) motion[place][i]=0;
    }
}

extern "C" void orbit_process(const Op1fEffectBlock*) OP1F_NAMED("orbit_process");
extern "C" void orbit_process(const Op1fEffectBlock* b) {
    if(!b || b->bytes<44 || !b->on || b->frames!=64 || !b->state || !b->values || !b->left || !b->right) return;
    auto& s=*static_cast<OrbitState*>(b->state);
    const unsigned code=setting(b->place), mode=code>>21;
    const int speed=unit(b->values[0]), drift=unit(b->values[1]);
    const int space=unit(b->values[2]), mix=unit(b->values[3]);
    const int step=(55+mul(4900,mul(speed,speed)))*97;
    const int depth=as_setting(code,0)*1000; // Q8 frames. Max +/- 8.77 ms.
    const int lag=(12*44*256)+as_setting(code,1)*1900; // 12..29 ms.
    const int shade=2100+as_setting(code,2)*290;
    if(s.magic!=0x4f524254u || b->fresh) {
        s.magic=0x4f524254u;
        s.phase[0]=0; s.phase[1]=0x55555555u; s.phase[2]=0xaaaaaaaau;
        s.head=s.history=0; s.tone[0]=s.tone[1]=0;
        s.step=step; s.depth=depth; s.drift=drift; s.lag=lag;
        s.space=space; s.mix=mix; s.shade=shade;
        for(unsigned k=0;k<3;++k) s.wave[k]=shape(s.phase[k],mode);
    }
    int peak=0;
    for(unsigned i=0;i<64;++i) {
        const int left=b->left[i]>>16,right=b->right[i]>>16;
        s.delay[0][s.head]=short(left);
        s.delay[1][s.head]=short(right);
        s.step=step_toward(s.step,step);
        s.depth=step_toward(s.depth,depth);
        s.lag=step_toward(s.lag,lag);
        s.drift=step_toward(s.drift,drift);
        s.space=step_toward(s.space,space);
        s.mix=step_toward(s.mix,mix);
        s.shade=step_toward(s.shade,shade);
        const int width=mul(s.space,s.space);
        const int centre=21299-(s.drift>>2)+mul(4000,width);
        const int outer=(32768-centre)>>1;
        const int wander=4*mul(s.step>>4,s.drift)+(s.step>>5);
        s.phase[0]+=unsigned(s.step);
        s.phase[1]+=unsigned(s.step-wander);
        s.phase[2]+=unsigned(s.step+(wander>>1));
        int wet_l=0,wet_r=0;
        const unsigned stereo=unsigned(s.space)<<15;
        const int wing=clamp(mul(47000,width),0,s.lag-s.depth-512);
        const int pan=mul(outer,width)>>1;
        for(unsigned k=0;k<3;++k) {
            const unsigned p=s.phase[k];
            const int wave=shape(p,mode), stereo_wave=k==0 ? wave : shape(p+stereo,mode);
            s.wave[k]=step_toward(s.wave[k],wave);
            const int wide=k==0 ? 0 : (k==1 ? -wing : wing);
            const int l=s.lag+mul(s.depth>>2,s.wave[k])*4+wide;
            const int r=s.lag+mul(s.depth>>2,clamp(stereo_wave+(s.wave[k]-wave),-32767,32767))*4-wide;
            const int balance=k==0 ? 0 : (k==1 ? pan : -pan);
            const int weight=k==0?centre:outer;
            wet_l+=mul(tap(s,0,l),weight+balance);
            wet_r+=mul(tap(s,1,r),weight-balance);
        }
        s.tone[0]+=mul(wet_l-s.tone[0],s.shade);
        s.tone[1]+=mul(wet_r-s.tone[1],s.shade);
        if(s.mix) {
            // Moderate energy loss where the dry and decorrelated taps
            // overlap. Both endpoints stay unchanged and the wet stays stereo.
            const int lift=mul(mul(s.mix,32768-s.mix),13800);
            const int l=clamp(lerp(left,s.tone[0],s.mix),-32768,32767);
            const int r=clamp(lerp(right,s.tone[1],s.mix),-32768,32767);
            const int headroom_l=32767-(l<0?-l:l);
            const int headroom_r=32767-(r<0?-r:r);
            const int positive_l=clamp(headroom_l,0,6200);
            const int positive_r=clamp(headroom_r,0,6200);
            b->left[i]=(l+clamp(mul(left,lift),-positive_l,positive_l))*65536;
            b->right[i]=(r+clamp(mul(right,lift),-positive_r,positive_r))*65536;
        }
        const int level_l=wet_l<0?-wet_l:wet_l, level_r=wet_r<0?-wet_r:wet_r;
        if(level_l>peak) peak=level_l;
        if(level_r>peak) peak=level_r;
        s.head=(s.head+1u)&ring_mask;
        if(s.history<ring_size) ++s.history;
    }
    if(b->place<places) for(unsigned k=0;k<3;++k) {
        const int radius=82+int(k)*23+(s.lag>>15);
        const int x=mul(radius,sine(s.phase[k]+0x40000000u))+mul(s.depth>>12,s.wave[k]);
        const int y=mul(25+mul(s.space,10+int(k)*7),sine(s.phase[k]));
        const unsigned glow=unsigned(clamp((peak>>8)+mul(s.drift,18),0,127));
        motion[b->place][k]=unsigned(x+512) | (unsigned(y+512)<<10) | (glow<<20) | (1u<<27);
    }
}

extern "C" void orbit_shown(unsigned,unsigned) OP1F_NAMED("orbit_shown");
extern "C" void orbit_shown(unsigned place,unsigned flags) {
    if(place!=shown_place || !field_ui::active(flags)) {
        gestures.clear();
        for(auto& v:turn_rest) v=0;
    }
    shown_place=place;shown_flags=flags;
    turns.shown(place,flags);
}

extern "C" int orbit_input(const Op1fInput*) OP1F_NAMED("orbit_input");
extern "C" int orbit_input(const Op1fInput* e) {
    if(!e || e->thread!=OP1F_KEY_THREAD || !e->mine || shown_place>=places ||
       !field_ui::active(shown_flags)) return 0;
    if(e->what==OP1F_UP) return 1;
    if(e->what==OP1F_DOWN && e->key==54 && !e->shift) {
        gestures.push(4); return 1;
    }
    if(e->what!=OP1F_TURN || e->key>=4) return 0;
    if(e->shift && e->key!=1) {
        gestures.push(e->key,e->turn);
        return 1;
    }
    return turns.take(*e,e->key);
}

extern "C" void orbit_frame(const Op1fFrame*) OP1F_NAMED("orbit_frame");
extern "C" void orbit_frame(const Op1fFrame* f) {
    if(!f || f->disk) return;
    if(!started) {
        for(unsigned p=0;p<=16;++p) dirty[p]=1;
        started=true;
    }
    for(unsigned p=0;p<places;++p) if(dirty[p]) { dirty[p]=0; read_setting(p); }
    attach();
    const unsigned p=shown_place, flags=shown_flags;
    if(p>=places || f->page!=&op1f_card_orbit || !(flags&OP1F_SHOWN_UP)) return;
    if(field_ui::active(flags)) {
        turns.apply(&op1f_card_orbit,p);
        apply(p);
    }
    if(!doc) return;
    const bool off=(flags&OP1F_SHOWN_OFF)!=0;
    if(off!=off_visible) { field_ui::show(off_group,off); off_visible=off; }
    const unsigned code=setting(p);
    const bool shift=f->shift!=0;
    if(shift!=prior_shift) {
        field_ui::show(shift_group,shift);
        for(auto* label:main_labels) field_ui::show(label,!shift);
        prior_shift=shift;
    }
    if(int(code>>21)!=presented_mode) {
        presented_mode=int(code>>21);
        for(int i=0;i<3;++i) field_ui::show(mode_icons[i],i==presented_mode);
    }
    for(unsigned i=0;i<4;++i) {
        int v=0;
        if(op1f_param_heard(&op1f_card_orbit,0,p,i,&v)!=0) continue;
        if(shift && i!=1) v=as_setting(code,i==0?0:i-1)*331;
        const int n=int(field_ui::percent(v));
        if(n!=presented[i] && field_ui::number(doc,names[i],v,i<2)) presented[i]=n;
    }
    for(unsigned i=0;i<3;++i) {
        const unsigned current=motion[p][i];
        if(current==last_motion[i]) continue;
        last_motion[i]=current;
        const int x=current ? int(current&1023u)-512 : int(i)*62-62;
        const int y=current ? int((current>>10)&1023u)-512 : 0;
        const int matrix[]={1024,0,0,0,1024,0,x*1024,y*1024,1024};
        if(satellites[i]) op1f_move(satellites[i],matrix);
        field_ui::show(halo[i],current && ((current>>20)&127u)>35u);
    }
}
