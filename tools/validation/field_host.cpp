#include "build_r6e_card.h"
#include "host_entry.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#ifdef DEVICE_VIRUS
#include "virus_dsp.hpp"
#endif

namespace fs=std::filesystem;
static int words[8], effective[8];
static unsigned elapsed, place, drawing;
static std::map<std::string,std::string> kept;
static std::map<unsigned,std::vector<unsigned char>> memory;
static std::map<std::string,std::string> text_log;
static std::map<std::string,std::string> nodes;
static fs::path folder, audition_folder;
static unsigned drop_ticket, drop_delay;
static std::array<short,512> tape_data;
static Op1fSample tape{};
static const char* current_picture;
static bool reject_text;
static bool orbit_stock_available;
static std::map<std::string,bool> visibility;
#ifdef DEVICE_WAVE
static unsigned overview_moves;
static bool rise_arrow, fall_arrow;
static int sweep_top, sweep_bottom;
static bool wave_picture_unavailable, wave_bad_stand_in, check_fallback;
static unsigned wave_picture_attempts, wave_stands;
static int wave_heard_unavailable = -1, wave_stored_unavailable = -1;
static const char* wave_text_unavailable;
static std::vector<std::string> wave_fallback;
#endif
#ifdef DEVICE_OPTIC
static unsigned optic_reads;
static unsigned optic_memory_after;
#endif
#ifdef DEVICE_ENV_GAUGE
static std::array<int,2> gauge_rotation;
#endif
#if defined(DEVICE_DRIVE) && defined(DEVICE_WAVE)
static constexpr char drive_key[] = "wave_drive";
static constexpr char drive_number[] = "ppgText4";
#elif defined(DEVICE_DRIVE) && defined(DEVICE_OPTIC)
static constexpr char drive_key[] = "optic_drive";
static constexpr char drive_number[] = "v0";
#endif

static std::string loc(unsigned where,unsigned which,const char* key) {
    return std::to_string(where)+"/"+std::to_string(which)+"/"+key;
}
extern "C" int op1f_value_get(const Op1fCard*,unsigned where,unsigned which,const char* key,char* out,unsigned room) {
    const auto found=kept.find(loc(where,which,key));
    if(found==kept.end())return OP1F_NO_FILE;
    const auto& val=found->second;
    if(val.size()>=room)return OP1F_TOO_LARGE;
    std::memcpy(out,val.c_str(),val.size()+1);
    return int(val.size());
}
extern "C" int op1f_value_set(const Op1fCard*,unsigned where,unsigned which,const char* key,const char* text) {
    auto id=loc(where,which,key);
    if(text) kept[id]=text;
    else kept.erase(id);
    return 0;
}
extern "C" unsigned op1f_mask(){return 0;}
extern "C" void op1f_unmask(unsigned){}
extern "C" unsigned op1f_ms(){return elapsed;}
extern "C" int op1f_param_get(const Op1fCard*,unsigned,unsigned,unsigned index,int* out){
    assert(index<8);
#ifdef DEVICE_WAVE
    if (int(index)==wave_stored_unavailable) return OP1F_NOT_HERE;
#endif
    *out=words[index];
    return 0;
}
extern "C" int op1f_param_heard(const Op1fCard*,unsigned,unsigned,unsigned index,int* out){
    assert(index<8);
#ifdef DEVICE_WAVE
    if (int(index)==wave_heard_unavailable) return OP1F_NOT_HERE;
#endif
    *out=effective[index];
    return 0;
}
extern "C" int op1f_param_set(const Op1fCard*,unsigned,unsigned,unsigned index,int value){
    assert(index<8);
    words[index]=effective[index]=value;
    return 0;
}
extern "C" unsigned op1f_riding(const Op1fCard*,unsigned){return place<17?1u<<place:0u;}
extern "C" void* op1f_memory(const Op1fCard*,unsigned ask){
#ifdef DEVICE_OPTIC
    if (elapsed < optic_memory_after) return nullptr;
#endif
    const auto it=memory.find(ask);
    return it==memory.end()?nullptr:it->second.data();
}
extern "C" int op1f_list(const Op1fCard*,unsigned folder_id,char* names,unsigned bytes) {
    const fs::path& disk = folder_id ? audition_folder : folder;
    if (folder_id>1 || disk.empty()) return OP1F_NO_FOLDER;
    std::vector<std::string> files;
    if(fs::is_directory(disk))for(const auto& item:fs::directory_iterator(disk))
        if(item.is_regular_file())files.push_back(item.path().filename().string());
    std::sort(files.begin(),files.end());
    unsigned n=0, at=0;
    for(const auto& f:files) {
        if(f.empty() || f[0]=='.' || f.size()>39)continue;
        if(n==64 || f.size()+1>bytes-at)break;
        std::memcpy(names+at,f.c_str(),f.size()+1);
        at+=unsigned(f.size())+1;
        ++n;
    }
    return int(n);
}
extern "C" int op1f_read(const Op1fCard*,unsigned folder_id,const char* name,void* buf,unsigned room) {
#ifdef DEVICE_OPTIC
    ++optic_reads;
#endif
    const fs::path& disk = folder_id ? audition_folder : folder;
    if (folder_id>1 || disk.empty()) return OP1F_NO_FOLDER;
    if(std::strchr(name,'/') || std::strchr(name,'\\'))return OP1F_BAD_NAME;
    const auto p=disk/name;
    if(!fs::is_regular_file(p))return OP1F_NO_FILE;
    const auto n=fs::file_size(p);
    if(n>room)return OP1F_TOO_LARGE;
    std::ifstream in(p,std::ios::binary);
    return in.read(static_cast<char*>(buf),n)?int(n):OP1F_FAILED;
}
extern "C" const unsigned op1f_sample_1=1;
extern "C" int op1f_sample_get(const Op1fCard*,unsigned slot,Op1fSample* out) {
    if(slot) {*out={};return 0;}
    if(drop_delay && --drop_delay==0) {
        tape={};
        tape.data=tape_data.data();
        tape.room=529200;
        tape.capacity=tape.dropped=unsigned(tape_data.size());
        tape.done=drop_ticket;
        tape.answer=int(tape.dropped);
    }
    *out=tape;
    return 0;
}
extern "C" int op1f_sample_drop(const Op1fCard*,unsigned,unsigned slot) {
    assert(!slot);
    if(drop_delay)return OP1F_BUSY;
    drop_delay=4;
    return int(++drop_ticket);
}
extern "C" void* op1f_picture(const Op1fCard*,const char* name) {
#ifdef DEVICE_WAVE
    if (std::strcmp(name,"wave.svg")==0) {
        ++wave_picture_attempts;
        if (wave_picture_unavailable) return nullptr;
    }
#endif
    if(!orbit_stock_available && std::strcmp(name,"orbit_off.svg")==0) return nullptr;
    current_picture=name;
    return &current_picture;
}
extern "C" int op1f_page_stand_in(const Op1fCard*,unsigned,void* document){
#ifdef DEVICE_WAVE
    if (document) ++wave_stands;
    else wave_bad_stand_in=true;
#else
    (void)document;
#endif
    return 1;
}
extern "C" void* op1f_node(void*,const char* name) {
    return &nodes.try_emplace(name,name).first->second;
}
extern "C" void op1f_show(void* node,int show) {
    if(!node) return;
    const auto& id=*static_cast<const std::string*>(node);
    visibility[id]=show!=0;
    if(drawing) std::printf("SHOW\t%s\t%d\n",id.c_str(),show!=0);
}
extern "C" void op1f_move(void* node,const int* m) {
#ifdef DEVICE_WAVE
    if(node && static_cast<const std::string*>(node)->compare(0,2,"wb")==0) ++overview_moves;
#endif
#ifdef DEVICE_ENV_GAUGE
    if (node && *static_cast<const std::string*>(node) == "envNeedle")
        gauge_rotation = {m[0],m[1]};
#endif
    if(drawing && node) std::printf("MOVE\t%s\t%d\t%d\t%d\t%d\t%d\t%d\n",
        static_cast<const std::string*>(node)->c_str(),m[0],m[1],m[3],m[4],m[6],m[7]);
}
extern "C" int op1f_text_set(void*,const char* slot,const char* text,int width,unsigned alignment) {
#ifdef DEVICE_WAVE
    if (wave_text_unavailable && std::strcmp(slot,wave_text_unavailable)==0) return 0;
#endif
    if(reject_text && std::strstr(slot,"Popup"))return 0;
    text_log[slot]=text;
    if(drawing)std::printf("TEXT\t%s\t%s\t%d\t%u\n",slot,text,width,alignment);
    return 1;
}
extern "C" int op1f_text_width(void*,const char* node) {
#ifdef DEVICE_ORBIT
    // Speed is a ten-pixel label. Approximate its width for the desktop font.
    if(std::strcmp(node,"l0")==0) return int(text_log[node].size())*6;
#endif
    return int(text_log[node].size())*10;
}
extern "C" void* op1f_text_node(void* doc,const char* id){return op1f_node(doc,id);}
extern "C" void op1f_paint_box(void*,int x,int y,int w,int h,unsigned color) {
    if(drawing)std::printf("BOX\t%d\t%d\t%d\t%d\t%u\n",x,y,w,h,color);
}
extern "C" void op1f_paint_line(void*,int x1,int y1,int x2,int y2,int w,unsigned color) {
#ifdef DEVICE_WAVE
    if(x1>=66 && x1<=72 && x2>=66 && x2<=72) {
        sweep_top=std::min(sweep_top,std::min(y1,y2));
        sweep_bottom=std::max(sweep_bottom,std::max(y1,y2));
    }
    if(x1==66 && x2==69) {
        if(y2==y1-4) rise_arrow=true;
        if(y2==y1+4) fall_arrow=true;
    }
#endif
    if(drawing)std::printf("LINE\t%d\t%d\t%d\t%d\t%d\t%u\n",x1,y1,x2,y2,w,color);
}
extern "C" int op1f_paint_text(void* canvas,int x,int y,const char* text,unsigned color,int scale) {
#ifdef DEVICE_WAVE
    if (canvas && check_fallback) wave_fallback.emplace_back(text);
#endif
    if(drawing)std::printf("PAINT\t%d\t%d\t%s\t%u\t%d\n",x,y,text,color,scale);
    return (int(std::strlen(text))*6-1)*scale;
}

static void frame(unsigned shift=0,unsigned disk=0,bool with_canvas=true) {
#ifdef DEVICE_WAVE
    rise_arrow=fall_arrow=false;
    sweep_top=220; sweep_bottom=0;
#endif
    elapsed+=17;
    Op1fFrame f={sizeof(Op1fFrame),elapsed/17,elapsed,0,0,shift,0,&DEVICE_CARD,disk,with_canvas?&elapsed:nullptr};
    if(drawing)std::puts("TICK");
    DEVICE_FRAME(&f);
}

#ifdef DEVICE_WAVE
static bool wave_painted(const char* text) {
    return std::find(wave_fallback.begin(),wave_fallback.end(),text)!=wave_fallback.end();
}

static void verify_wave_display_retry() {
    DEVICE_SHOWN(0,OP1F_SHOWN_UP);
    check_fallback=true;
    wave_picture_unavailable=true;
    frame();
    wave_picture_unavailable=false;
    for (unsigned n=0;n<45;++n) frame();
    assert(wave_picture_attempts==2 && wave_stands==1 && !wave_bad_stand_in);
    assert(wave_painted("position") && wave_painted("30"));
    assert(text_log["ppgText0"]=="position" && text_log["ppgText4"]=="30");

    effective[2]=32767;
    frame(0,0,false);
    assert(text_log["ppgText6"]=="99");
    words[0]=0;
    wave_heard_unavailable=0;
    frame();
    assert(text_log["ppgText4"]=="00");
    wave_stored_unavailable=0;
    effective[2]=0;
    frame();
    assert(text_log["ppgText4"]=="--" && text_log["ppgText6"]=="00");
    wave_heard_unavailable=wave_stored_unavailable=-1;

    wave_text_unavailable="ppgText7";
    effective[3]=32767;
    wave_fallback.clear();
    frame();
    assert(wave_painted("99"));
    wave_text_unavailable=nullptr;
    wave_fallback.clear();
    frame();
    assert(text_log["ppgText7"]=="99" && !wave_painted("99"));
    std::puts("Wave display: artwork retry, canvas-free text updates, stored fallback, independent values, and rejected text recovery passed");
}
#endif
static void click(unsigned key) {
    Op1fInput e={sizeof(Op1fInput),OP1F_DOWN,key,0,0,0,0,1,nullptr,OP1F_KEY_THREAD};
    DEVICE_INPUT(&e);
    e.what=OP1F_UP;
    DEVICE_INPUT(&e);
    frame();
}
static void turn(unsigned axis,int delta,unsigned shift=0) {
    Op1fInput e={sizeof(Op1fInput),OP1F_TURN,axis,delta,0,0,shift,1,nullptr,OP1F_KEY_THREAD};
    const bool used=DEVICE_INPUT(&e)!=0;
    if(!used && axis<4) {
#ifdef IS_EFFECT
        if(!shift)words[axis]=effective[axis]=std::clamp(words[axis]+delta/4,0,32767);
#else
        const unsigned lane=axis+(shift?4:0);
        words[lane]=effective[lane]=std::clamp(words[lane]+delta/4,host_lows[lane],host_highs[lane]);
#endif
    }
    frame(shift);
}

static void verify_knobs() {
    DEVICE_SHOWN(place,OP1F_SHOWN_UP);
    for(unsigned k=0;k<48;++k)frame();
    for (unsigned axis=0;axis<4;++axis) {
        unsigned shifted=axis;
#ifdef DEVICE_VIRUS
        shifted+=4;
#elif defined(DEVICE_OPTIC)
        if(axis) shifted+=4;
#elif defined(DEVICE_WAVE)
        if(axis==1 || axis==2) shifted+=4;
#endif
        const int range=host_highs[axis]-host_lows[axis];
        if(range<100) continue;
        words[axis]=host_lows[axis]+range/2;
        effective[axis]=words[axis]+range/5;
        const int baseline=words[axis];
        turn(axis,512);
        assert(words[axis]==baseline);
        turn(axis,512);
        assert(words[axis]==baseline+(3*range+50)/100);
#ifdef DEVICE_DRIVE
        if (axis == 0) {
            const auto key = loc(OP1F_KEEP_SYNTH,0,drive_key);
            const int main = words[0], selector = words[4];
            turn(0,512,1);
            assert(!kept.count(key) && text_log[drive_number] == "00");
            turn(0,512,1);
            assert(kept.at(key) == "328" && text_log[drive_number] == "01");
            assert(words[0] == main && words[4] == selector);
            continue;
        }
#endif
#ifdef DEVICE_ORBIT
        if(axis!=1) {
            const auto identifier=loc(OP1F_KEEP_MASTER,0,"orbit_motion");
            const unsigned before=kept[identifier].empty()?25u|(35u<<7)|(66u<<14):std::stoul(kept[identifier]);
            turn(axis,1024,1);
            const unsigned lane=axis==0?0:axis-1;
            assert(std::stoul(kept[identifier])==before+(1u<<(7*lane)));
            continue;
        }
#endif
        const int shift_range=host_highs[shifted]-host_lows[shifted];
        words[shifted]=host_lows[shifted]+shift_range/2;
        effective[shifted]=words[shifted]+shift_range/4;
        const int start=words[shifted];
        turn(axis,-1024,1);
        assert(words[shifted]==start-(shift_range+50)/100);
    }
    std::puts("Knobs: 3% coarse, 1% Shift. Half-detents retained and stored values independent of LFO.");
}
struct MemoryGuard {
    std::vector<std::uint64_t> data;
    explicit MemoryGuard(unsigned bytes):data((bytes+7)/8+8,0) {
        for(unsigned n=0;n<4;++n) {
            data[n]=0x963fa301feb43a51ull;
            data[data.size()-1-n]=data[n];
        }
    }
    ~MemoryGuard(){
        for(unsigned n=0;n<4;++n)
            assert(data[n]==0x963fa301feb43a51ull && data[data.size()-1-n]==data[n]);
    }
    void* ptr(){return data.data()+4;}
};
static int pcm(double value) {
    return int(std::clamp(value,-.99999,.99999)*2147483648.0);
}
static double phase(unsigned i,double freq){return std::sin(6.283185307179586*i*freq/44100.0);}
static std::array<int,2> fixture(unsigned i,unsigned scenario) {
    if(i>=65536)return {0,0};
    const double t=i/44100.0, beat=std::fmod(t,.238);
    const unsigned h=i*1664525u+1013904223u;
    const double noise=double(int(h>>16)-32768)/32768.0;
    const double kick=.45*std::exp(-beat*34)*std::sin(6.283185307179586*(54*beat+1.9*(1-std::exp(-42*beat))));
    const double hat=.23*std::exp(-beat*69)*noise;
    const double attack=std::min(t*15,1.);
    const double a=attack*(.135*phase(i,110)+.08*phase(i,164.81)+.095*phase(i,220)+.039*phase(i,440)+.035*phase(i,659.25));
    const double b=attack*(.135*phase(i,110)+.115*phase(i,130.81)+.056*phase(i,329.63)+.057*phase(i,523.25));
    if(scenario==0)return {pcm(kick+hat),pcm(kick-hat*.7)};
    if(scenario==1)return {pcm(a),pcm(b)};
    return {pcm((kick+hat)*.96+a*.82),pcm((kick-hat*.7)*.96+b*.82)};
}
static std::FILE* output(const std::string& name) {
    if(name=="-")return nullptr;
    auto* f=std::fopen(name.c_str(),"wb");
    assert(f);
    return f;
}

#ifdef IS_EFFECT
static void fx(unsigned scenario,unsigned p,unsigned bytes,const std::string& path,bool stress) {
    MemoryGuard state(bytes);
    DEVICE_RESET(p,state.ptr());
    place=p;
    auto* f=output(path);
    auto* dry=stress || path=="-"?nullptr:output(path+".dry");
    const unsigned blocks=stress?2304:1536;
    int left[64], right[64], v[4];
    std::uint64_t saturation=0;
    int bound=0;
    for(unsigned b=0;b<blocks;++b) {
        for(unsigned k=0;k<4;++k)v[k]=stress && b<800 ? int((b*97u+k*8137u)&32767u):words[k];
        if(stress && b>=800)v[0]=v[1]=v[2]=v[3]=32767;
        for(unsigned k=0;k<64;++k) {
            const auto input=fixture(b*64+k,scenario);
            left[k]=input[0];right[k]=input[1];
            if(dry)std::fwrite(input.data(),4,2,dry);
        }
        Op1fEffectBlock block={sizeof(Op1fEffectBlock),p,64,left,right,v,1,unsigned(b==0),60211200,1,state.ptr()};
        DEVICE_RENDER(&block);
        for(unsigned k=0;k<64;++k) {
            if(left[k]>2147300000 || left[k]<-2147300000 || right[k]>2147300000 || right[k]<-2147300000)
                ++saturation;
            const int magnitude=std::max(std::abs(left[k]>>1),std::abs(right[k]>>1));
            bound=std::max(bound,magnitude);
            if(f){int pair[]={left[k],right[k]};std::fwrite(pair,4,2,f);}
        }
    }
    if(f)std::fclose(f);
    if(dry)std::fclose(dry);
    std::printf("FX place=%u source=%u stress=%u peakQ30=%d rail_frames=%llu\n",
                p,scenario,unsigned(stress),bound,(unsigned long long)saturation);
}
static void chain_file(unsigned bytes,const std::string& path) {
    auto* in=std::fopen((path+".in").c_str(),"rb");
    auto* out=output(path+".out");
    assert(in && out);
    MemoryGuard state(bytes);
    DEVICE_RESET(place,state.ptr());
    int stereo[128], left[64], right[64];
    unsigned fresh=1;
    while (std::fread(stereo,4,128,in)==128) {
        for(unsigned k=0;k<64;++k) {left[k]=stereo[k*2];right[k]=stereo[k*2+1];}
        Op1fEffectBlock block={sizeof(Op1fEffectBlock),place,64,left,right,words,1,fresh,60211200,1,state.ptr()};
        DEVICE_RENDER(&block);
        fresh=0;
        for(unsigned k=0;k<64;++k) {stereo[k*2]=left[k];stereo[k*2+1]=right[k];}
        std::fwrite(stereo,4,128,out);
    }
    std::fclose(in);std::fclose(out);
}
#else
static void synth(unsigned bytes,unsigned channels,const std::string& path,bool stress) {
    std::vector<MemoryGuard*> states;
    for(unsigned i=0;i<6;++i)states.push_back(new MemoryGuard(bytes));
    auto* f=output(path);
    std::uint64_t rails=0, nonzero=0;
    unsigned peak=0;
    std::uint64_t chord_peak=0;
    const double notes[]={110,130.81,164.81,220,277.18,329.63};
    for(unsigned b=0;b<240;++b)frame();
    for(unsigned b=0;b<896;++b) {
        int v[8];
        std::copy(words,words+8,v);
        if(stress && b>=300 && b<490) {
            for(unsigned k=0;k<4;++k)v[k]=int((b*977u+k*613u)&32767u);
        }
        if(stress && b>=490) for(unsigned k=0;k<4;++k)v[k]=32767;
#ifdef DEVICE_VIRUS
        if(stress && b>=240) {
            v[6]=32767;
            v[7]=b&32 ? 16383 : -16384;
        }
#endif
        std::int64_t sum[2][128]{};
        for(unsigned voice=0;voice<6;++voice) {
            int out[256];
            std::fill(out,out+256,0x20137791);
            const unsigned ev=b==0?OP1F_VOICE_FRESH|OP1F_VOICE_BEGINS:
                               b==560?OP1F_VOICE_ENDS:0;
            const auto step=unsigned((notes[voice]*(stress && (b&32)?3.:1.))*4294967296.0/88200.0);
            Op1fVoiceBlock block={sizeof(Op1fVoiceBlock),0,voice,128,88200,out,v,step,
                                  int((85u+voice*7u)<<24),ev,60211200,1,states[voice]->ptr()};
            DEVICE_RENDER(&block);
            for(unsigned i=0;i<128*channels;++i) {
                const int val=out[i];
                assert(val!=0x20137791);
                sum[i%channels][i/channels]+=val;
                peak=std::max(peak,unsigned(std::abs(val>>1)));
                if(val>=2147300000 || val<=-2147300000)++rails;
                if(val)++nonzero;
            }
        }
        const double envelope=b<8?b/8.0:b<=560?1.:std::exp(-double(b-560)/76.);
        for(unsigned i=0;i<128;i+=2) {
            int stereo[2];
            for(unsigned ch=0;ch<2;++ch) {
                const auto* lane=sum[ch%channels];
                const auto word=(lane[i]+lane[i+1])>>1;
                chord_peak=std::max(chord_peak,std::uint64_t(std::abs(word)));
                stereo[ch]=int(std::clamp(word*envelope,-2147483647.,2147483647.));
            }
            if(f) std::fwrite(stereo,4,2,f);
        }
    }
    for(auto* s:states)delete s;
    if(f)std::fclose(f);
    assert(nonzero);
#ifdef DEVICE_VIRUS
    assert(!rails && chord_peak<2147483648ULL);
#endif
#ifdef DEVICE_DRIVE
    if (path.find("drive-") != std::string::npos) assert(!rails && chord_peak<2147483648ULL);
#endif
    std::printf("SYNTH peakQ30=%u sumPeakQ31=%llu nonzero=%llu rail_samples=%llu six voices\n",
                peak,(unsigned long long)chord_peak,(unsigned long long)nonzero,(unsigned long long)rails);
}
#endif

#ifdef DEVICE_VIRUS
static void virus_resonance(unsigned bytes, const std::string& path) {
    for (int cutoff : {8192,16384,24576}) {
        for (int res : {21463,32603,32767}) {
            virus_dsp::Filter filter{};
            virus_dsp::set_filter(filter,cutoff,res,true);
            unsigned crossings=0;
            int last=0;
            double early=0, late=0;
            for (int n=0;n<4096;++n) {
                const int value=filter.tick(n==0?20000:0);
                if (n>=16 && n<512) early+=value*double(value);
                if (n>=2048) {
                    late+=value*double(value);
                    if (n>2048 && value>0 && last<=0) ++crossings;
                }
                last=value;
            }
            const double decay=10*std::log10((late+1)/2048/((early+1)/496));
            std::printf("Virus SVF cutoff=%d Res=%d late_vs_early=%.2f dB, tail %.1f Hz\n",
                        cutoff,res,decay,crossings*44100./2048);
            if (res==32767) {
                const double hz=62*std::pow(13200./62,cutoff/32768.);
                assert(decay>-16 && std::abs(crossings*44100./2048-hz)<hz*.06+22);
            }
        }
    }
    words[0]=24000; words[1]=8500; words[3]=6600; words[4]=0; words[5]=0;
    words[7]=0;
    for (int res : {21463,32767}) {
        words[6]=res;
        words[2]=19900;
        synth(bytes,1,path+"-"+std::to_string(res)+".pcm",false);
    }
    kept[loc(OP1F_KEEP_SYNTH,0,"virus_stack")]="1";
    DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
    synth(bytes,1,"-",true);
}
#endif

#ifndef IS_EFFECT
static std::uint64_t synth_probe(unsigned bytes,unsigned channels,unsigned note=220) {
    MemoryGuard state(bytes);
    std::uint64_t power=0;
    for(unsigned k=0;k<24;++k) {
        int out[256]{};
        unsigned events=k==0?(OP1F_VOICE_FRESH|OP1F_VOICE_BEGINS):0;
        const auto step=unsigned(note*4294967296.0/88200.0);
        Op1fVoiceBlock block={sizeof(Op1fVoiceBlock),0,0,128,88200,out,effective,step,
                              120<<24,events,60211200,1,state.ptr()};
        DEVICE_RENDER(&block);
        for(unsigned i=0;i<128*channels;++i)power+=unsigned(std::abs(out[i]>>16));
    }
    return power;
}
#endif
#ifdef DEVICE_WAVE
static void wave_library(unsigned bytes,const fs::path& audio) {
    std::vector<fs::path> banks;
    for (const auto& item : fs::directory_iterator(folder))
        if (item.is_regular_file() && item.path().extension()==".wav" && item.file_size()==32812)
            banks.push_back(item.path().filename());
    std::sort(banks.begin(),banks.end());
    assert(banks.size()==19);
    DEVICE_SHOWN(0,OP1F_SHOWN_UP);
    for(unsigned i=0;i<300;++i)frame();
    effective[1]=0;
    effective[3]=0;
    for (const auto& bank : banks) {
        const auto name=bank.stem().string();
        click(54);
        for(unsigned i=0;i<28 && text_log["pickerName"]!=name;++i)turn(0,1024);
        assert(text_log["pickerName"]==name);
        click(54);
        assert(kept.at(loc(OP1F_KEEP_SYNTH,0,"wave_file"))=="\""+bank.string()+"\"");
        assert(!visibility["waveBrowser"]);
        auto* capture=output((audio/(name+".pcm")).string());
        assert(capture);
        unsigned hash[3]{},peak=0;
        for(unsigned take=0;take<3;++take) {
            MemoryGuard voice(bytes);
            effective[0]=take==2 ? 32767 : int(take*16384);
            unsigned sum=2166136261u;
            constexpr unsigned blocks=192;
            for(unsigned block=0;block<blocks;++block) {
                int data[128]{};
                const unsigned event=block==0?OP1F_VOICE_FRESH|OP1F_VOICE_BEGINS:0;
                const unsigned pitch=unsigned(130.8128*4294967296.0/88200.0);
                const Op1fVoiceBlock input={sizeof(Op1fVoiceBlock),0,0,128,88200,data,effective,pitch,
                                           104<<24,event,60211200,1,voice.ptr()};
                DEVICE_RENDER(&input);
                for(unsigned n=0;n<128;n+=2) {
                    const int sample=data[n]/2+data[n+1]/2;
                    peak=std::max(peak,unsigned(std::abs(sample>>1)));
                    sum=(sum^unsigned(sample))*16777619u;
                    const double time=double(block*128+n);
                    const double gain=std::min(1.,std::min(time/1024,(blocks*128-time)/3400));
                    const int stereo[]={int(sample*gain),int(sample*gain)};
                    std::fwrite(stereo,4,2,capture);
                }
            }
            hash[take]=sum;
        }
        std::fclose(capture);
        assert(peak>65536 && peak<1073000000u && hash[0]!=hash[1] && hash[1]!=hash[2]);
        std::printf("Wave %s: three distinct positions, peak %.2f dBFS\n",name.c_str(),20*std::log10(peak/1073741824.));
    }
    std::puts("Wave: 19 banks available together with a malformed WAV excluded");
}
#endif
#ifdef DEVICE_ORBIT
static void orbit_space(unsigned bytes,const std::string& path) {
    double side[2]{}, mid[2]{};
    for(unsigned width=0;width<2;++width) {
        MemoryGuard state(bytes);
        DEVICE_RESET(place,state.ptr());
        auto* f=output(path+"-"+std::to_string(width)+".pcm");
        int values[]={words[0],words[1],width?32767:0,32767};
        for(unsigned n=0;n<1200;++n) {
            int l[64],r[64];
            for(unsigned i=0;i<64;++i) {
                const auto in=fixture(n*64+i,2);
                l[i]=r[i]=in[0]/2+in[1]/2;
            }
            Op1fEffectBlock block={sizeof(Op1fEffectBlock),place,64,l,r,values,1,unsigned(n==0),60211200,1,state.ptr()};
            DEVICE_RENDER(&block);
            for(unsigned i=0;i<64;++i) {
                assert(std::abs(l[i]>>1)<1073000000 && std::abs(r[i]>>1)<1073000000);
                const double a=l[i]/2147483648.,b=r[i]/2147483648.;
                mid[width]+=(a+b)*(a+b);side[width]+=(a-b)*(a-b);
                if(f) { const int pair[]={l[i],r[i]};std::fwrite(pair,4,2,f); }
            }
        }
        if(f) std::fclose(f);
    }
    std::printf("Space 00/99 from mono, wet: side at 99 %.2f dB relative to mid; mono delta %.2f dB\n",
                10*std::log10(side[1]/mid[1]),10*std::log10(mid[1]/mid[0]));
    std::fflush(stdout);
    assert(side[0]==0 && side[1]>mid[1]*.025 && mid[1]>mid[0]*.50);
}

static void animate_orbit(unsigned bytes,unsigned count) {
    MemoryGuard state(bytes);
    DEVICE_RESET(place,state.ptr());
    int left[64],right[64];
    for(unsigned block=0;block<count;++block) {
        for(unsigned k=0;k<64;++k) {
            const auto sample=fixture(block*64+k,1);
            left[k]=sample[0];right[k]=sample[1];
        }
        Op1fEffectBlock b={sizeof(Op1fEffectBlock),place,64,left,right,effective,1,
                           unsigned(block==0),60211200,1,state.ptr()};
        DEVICE_RENDER(&b);
    }
}
#endif

#ifdef DEVICE_OPTIC
static void optic_blocks(MemoryGuard& state, unsigned note, unsigned velocity,
                         unsigned count, unsigned event, std::vector<int>& dest) {
    const unsigned step=unsigned(440.0*std::pow(2.0,(double(note)-69.0)/12.0)*4294967296.0/88200.0+.5);
    const unsigned before=optic_reads;
    for (unsigned block=0;block<count;++block) {
        int pcm[256];
        std::fill(pcm,pcm+256,0x20137791);
        const Op1fVoiceBlock b={sizeof(Op1fVoiceBlock),0,0,128,88200,pcm,effective,step,
            int(velocity<<24),block==0?event:0,60211200,1,state.ptr()};
        DEVICE_RENDER(&b);
        assert(std::none_of(pcm,pcm+256,[](int word){return word==0x20137791 || std::abs(word>>1)>=1073000000;}));
        dest.insert(dest.end(),pcm,pcm+256);
    }
    assert(optic_reads==before);
}
static std::vector<int> optic_note(unsigned bytes, unsigned note=60, unsigned velocity=100, unsigned blocks=24) {
    MemoryGuard voice(bytes);
    std::vector<int> audio;
    optic_blocks(voice,note,velocity,blocks,OP1F_VOICE_FRESH|OP1F_VOICE_BEGINS,audio);
    assert(std::any_of(audio.begin(),audio.end(),[](int value){return value>10000 || value < -10000;}));
    return audio;
}
static void optic_tremolo(unsigned bytes) {
    assert(words[4]==effective[4]);
    const auto dry=optic_note(bytes);
    effective[4]=words[4]<16384?32767:0;
    const auto wet=optic_note(bytes);
    effective[4]=words[4];
    double dry_energy=0, wet_energy=0, dot=0;
    for (unsigned i=0;i<dry.size();++i) {
        const double a=dry[i], b=wet[i];
        dry_energy+=a*a;
        wet_energy+=b*b;
        dot+=a*b;
    }
    const double db=10*std::log10(wet_energy/dry_energy);
    assert(db < -3.9 && db > -12.2 && dot/std::sqrt(dry_energy*wet_energy) > .9999);
    std::printf("Optic %s: Tremolo %.2f dB at the far end, same source waveform\n",text_log["discName"].c_str(),db);
}
static void optic_discs(unsigned bytes) {
    const char* names[]={"choir","flute","strings","reeds","hollow pipe","wire chime","nasal brass","brittle glass"};
    effective[1]=effective[5]=0;
    auto prior=optic_note(bytes);
    for (unsigned i=0;i<8;++i) {
        words[4]=effective[4]=int(i)*4681;
        DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
        frame();
        assert(text_log["discName"]==names[i]);
        const auto take=optic_note(bytes);
        assert(i?prior!=take:prior==take);
        prior=take;
        optic_tremolo(bytes);
    }
    assert(!optic_reads);
}
static void optic_choose(int delta) {
    click(54);
    for (int i=0;i<std::abs(delta);++i) turn(0,delta<0?-1024:1024);
    click(54);
}
static void optic_library(unsigned bytes) {
    const std::array<const char*,3> names{{"Concert Harp","Kalimba","Ocarina"}};
    const unsigned wavs[]={22,8,12};
    for(unsigned i=0;i<3;++i) {
        click(54);
        for(unsigned k=0;k<16 && text_log["choiceName"]!=names[i];++k) turn(0,1024);
        assert(text_log["choiceName"]==names[i]);
        const unsigned reads=optic_reads;
        click(54);
        for(unsigned k=0;k<40;++k) frame();
        assert(text_log["discName"]==names[i] && optic_reads==reads+wavs[i]+1);
        assert(optic_note(bytes,60,72,140)!=optic_note(bytes,72,104,140));
        std::printf("%s: picker preloaded %u WAVs and played two key zones\n",names[i],wavs[i]);
    }
}
static void optic_select(const char* name,const char* collection) {
    click(54);
    for(unsigned i=0;i<26 && (text_log["choiceName"]!=name || text_log["choiceKind"]!=collection);++i)
        turn(0,1024);
    assert(text_log["choiceName"]==name && text_log["choiceKind"]==collection);
    click(54);
    for(unsigned i=0;i<70;++i)frame();
    assert(text_log["discName"]==name);
}
static void optic_folders(unsigned bytes,bool restart) {
    const auto key=loc(OP1F_KEEP_SYNTH,0,"optic_instrument");
    DEVICE_SHOWN(0,OP1F_SHOWN_UP);
    if(restart) {
        kept[key]="\"1/Hohner Accordion.sfz\"";
        for(unsigned i=0;i<45;++i)frame();
        assert(text_log["discName"]=="Hohner Accordion" && optic_reads==12);
        optic_note(bytes,60,100,48);
        std::puts("Optic Auditions patch restored from its stored library in a fresh session");
        return;
    }
    frame();
    effective[1]=effective[5]=0;
    optic_select("Prism Tines","Optic Samples");
    assert(kept.at(key)=="\"Prism Tines.sfz\"" && optic_reads==7);
    const auto sample=optic_note(bytes,60,100,64);
    optic_select("Prism Tines","Optic Auditions");
    assert(kept.at(key)=="\"1/Prism Tines.sfz\"" && optic_reads==19);
    const auto audition=optic_note(bytes,60,100,64);
    assert(sample!=audition);
    for(const char* stored : {"\"Prism Tines.sfz\"","\"1/Prism Tines.sfz\""}) {
        kept[key]=stored;
        DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
        frame();
        assert(optic_note(bytes,60,100,64)==(stored[1]=='1'?audition:sample));
    }
    assert(optic_reads==19);
    std::puts("Optic: equal SFZ file names in two folders played distinct sources and recalled the correct one");
    struct Case {const char* name; const char* library; unsigned note;};
    const Case cases[]={
        {"Concert Harp","Optic Samples",60},{"Kalimba","Optic Samples",60},{"Ocarina","Optic Samples",69},
        {"Finger Bass YR","Optic Auditions",34},{"Hohner Accordion","Optic Auditions",60},
        {"Tubular Bells","Optic Auditions",64},{"FSBS Jazz Guitar","Optic Auditions",64},
        {"Ergo Bowed","Optic Auditions",39},
    };
    for(const auto& item : cases) {
        optic_select(item.name,item.library);
        optic_note(bytes,item.note,100,220);
        std::printf("%s: %s picker, preloaded playback passed\n",item.library,item.name);
    }
}
static std::vector<int> optic_run(unsigned bytes, const std::string& filename) {
    const auto saved=kept;
    const auto factory=optic_note(bytes);
    assert(optic_reads==0);
    std::puts("FRAME\tbrowser");
    click(54);
    for (int i=0;i<8;++i) turn(0,1024);
    assert(text_log["choiceName"]=="Prism Tines");
    std::puts("FRAME\tloading");
    click(54);
    frame();frame();
    assert(optic_reads==3 && kept==saved);
    std::puts("FRAME\tuser");
    for(unsigned i=0;i<12;++i)frame();
    const auto selected=kept;
    assert(selected.at(loc(OP1F_KEEP_SYNTH,0,"optic_instrument"))=="\"Prism Tines.sfz\"");
    assert(text_log["discName"]=="Prism Tines" && optic_reads==7);
    std::vector<int> captures;
    auto* out=output(filename);
    int peak=0;
    const int saved_age=effective[1];
    effective[1]=0;
    optic_tremolo(bytes);
    for (unsigned note : {48u,60u,72u}) {
        const auto soft=optic_note(bytes,note,49,400);
        const auto firm=optic_note(bytes,note,105,400);
        assert(soft!=firm && soft==optic_note(bytes,note,79,400));
        bool stereo=false;
        for (unsigned i=0;i<soft.size();i+=2) if (soft[i]!=soft[i+1]) stereo=true;
        assert(stereo);
        assert(std::find(captures.begin(),captures.end(),soft[240])==captures.end());
        captures.push_back(soft[240]);
        if(out)for (const auto* sound : {&soft,&firm}) for (unsigned i=0;i<soft.size();i+=4) {
            const double fade=std::min(1.,double(soft.size()-i)/6950.);
            const int stereo_pair[]={int(((*sound)[i]/2+(*sound)[i+2]/2)*fade),int(((*sound)[i+1]/2+(*sound)[i+3]/2)*fade)};
            peak=std::max(peak,std::abs(stereo_pair[0]));
            std::fwrite(stereo_pair,4,2,out);
        }
    }
    if(out)std::fclose(out);
    const auto baseline=optic_note(bytes,60,105,100);
    for (unsigned control : {0u,1u,2u,3u,5u,6u,7u}) {
        const int previous=effective[control];
        effective[control]=32767;
        assert(baseline!=optic_note(bytes,60,105,100));
        effective[control]=previous;
    }
    const int bloom_before=effective[3], time_before=effective[7];
    effective[3]=0;effective[7]=32767;
    const auto open=optic_note(bytes,60,105,240);
    effective[3]=32767;
    const auto slow=optic_note(bytes,60,105,240);
    auto energy=[](const std::vector<int>& pcm,unsigned at,unsigned count) {
        double total=0;
        for(unsigned i=at;i<at+count;++i) {
            const double scaled=pcm[i]/2147483648.;
            total+=scaled*scaled;
        }
        return total;
    };
    const double attack=10*std::log10(energy(slow,0,4096)/energy(open,0,4096));
    const double later=10*std::log10(energy(slow,48000,4096)/energy(open,48000,4096));
    std::printf("RECEIPT\tOptic Bloom 99 vs 00 at slow time: onset %.2f dB, early sustain %.2f dB\n",attack,later);
    std::fflush(stdout);
    assert(attack < -6 && later > attack + 4);
    if (auto* bloom=output(filename+"-bloom")) {
        for(const auto* take : {&open,&slow})
            for(unsigned i=0;i<take->size();i+=4) std::fwrite(take->data()+i,4,2,bloom);
        std::fclose(bloom);
    }
    effective[3]=bloom_before;effective[7]=time_before;
    assert(baseline!=factory);
    drawing=0;
    synth(bytes,2,filename+"-chord",false);
    drawing=1;
    std::puts("FRAME\tbloom");
    const int previous_bloom=effective[3];
    effective[3]=32767;
    optic_note(bytes,60,106,78);
    frame();
    std::puts("FRAME\trest");
    for(unsigned i=0;i<9;++i)frame();
    effective[3]=previous_bloom;
    std::puts("FRAME\tmissing");
    optic_choose(3);
    for(unsigned i=0;i<12;++i)frame();
    assert(kept==selected && baseline==optic_note(bytes,60,105,100));
    std::puts("FRAME\tcache");
    const unsigned before=optic_reads;
    kept=saved;DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);frame();
    kept=selected;DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);frame();
    assert(optic_reads==before && baseline==optic_note(bytes,60,105,100));

    optic_choose(1);
    click(57);
    for(unsigned i=0;i<5;++i)frame();
    assert(kept==selected);
    const unsigned before_abort=optic_reads;
    frame(0,1);frame(0,1);
    assert(optic_reads==before_abort);
    frame();

    MemoryGuard old_voice(bytes);
    std::vector<int> old_output;
    optic_blocks(old_voice,60,100,1,OP1F_VOICE_FRESH|OP1F_VOICE_BEGINS,old_output);
    optic_choose(1);
    for(unsigned i=0;i<5;++i)frame();
    assert(text_log["discName"]=="Test continuous");
    MemoryGuard voice(bytes);
    std::vector<int> held_audio, released_audio;
    optic_blocks(voice,60,100,50,OP1F_VOICE_FRESH|OP1F_VOICE_BEGINS,held_audio);
    optic_blocks(voice,60,100,60,OP1F_VOICE_ENDS,released_audio);
    assert(std::any_of(released_audio.end()-256,released_audio.end(),[](int v){return std::abs(v)>500000;}));
    optic_choose(1);
    for(unsigned i=0;i<5;++i)frame();
    assert(text_log["discName"]=="Test sustain");
    old_output.clear();
    optic_blocks(old_voice,60,100,3,0,old_output);
    assert(std::all_of(old_output.begin(),old_output.end(),[](int v){return !v;}));
    held_audio.clear();released_audio.clear();
    optic_blocks(voice,60,100,50,OP1F_VOICE_FRESH|OP1F_VOICE_BEGINS,held_audio);
    optic_blocks(voice,60,100,400,OP1F_VOICE_ENDS,released_audio);
    assert(std::all_of(released_audio.end()-256,released_audio.end(),[](int v){return !v;}));
    effective[1]=saved_age;
    std::printf("RECEIPT\tOptic: six key/velocity zones, stereo, disk-free audio callback, retained factory fallback, all macros, cache reload, abort, missing file, loop release and replaced-buffer voice guard. audition peakQ31=%d\n",peak);
    return captures;
}
#endif

#ifdef DEVICE_DRIVE
static std::vector<int> drive_note(unsigned bytes, unsigned channels) {
    MemoryGuard state(bytes);
    std::vector<int> result;
    const unsigned step = unsigned(261.6256 * 4294967296.0 / 88200.0);
    for (unsigned tick = 0; tick < 240; ++tick) {
        int pcm[256]{};
        const unsigned events = !tick ? OP1F_VOICE_FRESH | OP1F_VOICE_BEGINS :
                                   tick == 190 ? OP1F_VOICE_ENDS : 0;
        const Op1fVoiceBlock input = {sizeof(Op1fVoiceBlock),0,0,128,88200,pcm,effective,step,
                                      102<<24,events,60211200,1,state.ptr()};
        DEVICE_RENDER(&input);
        for (unsigned i = 0; i < 128; i += 2) {
            for (unsigned c = 0; c < 2; ++c) {
                const unsigned side = c % channels;
                const int sample = pcm[i * channels + side] / 2 + pcm[(i+1) * channels + side] / 2;
                assert(std::abs(sample >> 1) < 1073000000);
                result.push_back(sample);
            }
        }
    }
    return result;
}

static void drive_capture(const std::string& path, const std::vector<int>& audio) {
    FILE* f = output(path);
    assert(f && std::fwrite(audio.data(),sizeof(int),audio.size(),f) == audio.size());
    std::fclose(f);
}

static void drive_fixture(unsigned bytes, unsigned channels, const std::string& path, bool restart) {
    const auto key = loc(OP1F_KEEP_SYNTH,0,drive_key);
    // Remove input motion and randomized grit from the level-matched takes.
    words[1]=effective[1]=0;
    words[3]=effective[3]=0;
#ifdef DEVICE_OPTIC
    words[5]=effective[5]=0;
#endif
    if (restart) kept[key]="32767";
    DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_START);
    for (unsigned i=0;i<100;++i) frame();
    DEVICE_SHOWN(0,OP1F_SHOWN_UP);
    frame(1);
    if (restart) {
        assert(text_log[drive_number] == "99");
        drive_capture(path,drive_note(bytes,channels));
        std::puts("Drive restored on a new start before any knob input");
        return;
    }
    assert(text_log[drive_number] == "00");
    for (unsigned source=0;source<2;++source) {
        if (source) {
#ifdef DEVICE_WAVE
            click(54);
            for (unsigned n=0;n<28 && text_log["pickerName"]!="Copper Pulse";++n) turn(0,1024);
            assert(text_log["pickerName"]=="Copper Pulse");
            click(54);
            frame();
#else
            optic_select("Prism Tines","Optic Samples");
#endif
        }
        const std::string prefix = path + (source ? "-user" : "-factory");
        const auto dry = drive_note(bytes,channels);
        assert(std::any_of(dry.begin(),dry.end(),[](int sample){return sample!=0;}));
        drive_capture(prefix + "-00.pcm",dry);
        turn(0,45*1024,1);
        assert(text_log[drive_number] == "45");
        const auto mid = drive_note(bytes,channels);
        drive_capture(prefix + "-45.pcm",mid);
        std::printf("Drive 45 six-voice %s stress\n",source ? "user" : "factory");
        synth(bytes,channels,prefix + "-chord-45.pcm",true);
        turn(0,128*1024,1);
        assert(text_log[drive_number] == "99" && kept.at(key) == "32767");
        const auto full = drive_note(bytes,channels);
        assert(mid!=dry && full!=mid && full!=dry);
        drive_capture(prefix + "-99.pcm",full);
        DEVICE_SHOWN(1,OP1F_SHOWN_UP);
        frame(1);
        assert(text_log[drive_number]=="00" && !kept.count(loc(OP1F_KEEP_SYNTH,1,drive_key)));
        DEVICE_SHOWN(0,OP1F_SHOWN_UP);
        frame(1);
        kept.erase(key);
        DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
        frame(1);
        assert(text_log[drive_number]=="00" && drive_note(bytes,channels)==dry);
        kept[key]="32767";
        DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
        frame(1);
        assert(text_log[drive_number]=="99" && drive_note(bytes,channels)==full);
        std::printf("Drive 99 six-voice %s stress\n",source ? "user" : "factory");
        synth(bytes,channels,prefix + "-chord-99.pcm",true);
        turn(0,-128*1024,1);
        assert(text_log[drive_number]=="00" && kept.at(key)=="0");
        DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
        frame(1);
        assert(text_log[drive_number]=="00" && drive_note(bytes,channels)==dry);
    }
    std::puts("Drive: 00/45/99 on factory and user sources, slot isolation, neutral preset and saved recall");
}
#endif

int main(int argc,char** argv) {
    if(argc!=15)return 2;
    const std::string job=argv[1], output_name=argv[2];
    folder=argv[3];
    const unsigned bytes=std::stoul(argv[4]), channels=std::stoul(argv[5]);
    place=std::stoul(argv[6]);
    for(unsigned k=0;k<8;++k)words[k]=effective[k]=std::stoi(argv[7+k]);
    memory_prepare();
    for(unsigned i=0;i<tape_data.size();++i)tape_data[i]=short(24000*phase(i,227.0));
    if(job=="knobs") { verify_knobs(); return 0; }
#ifdef DEVICE_WAVE
    if(job=="wave-display-retry") { verify_wave_display_retry(); return 0; }
#endif
#ifdef DEVICE_DRIVE
    if(job=="drive" || job=="drive-restart") {
        drive_fixture(bytes,channels,output_name,job=="drive-restart");
        return 0;
    }
#endif
    if(job=="host") {
#ifdef IS_EFFECT
        for(unsigned scene=0;scene<3;++scene)
            fx(scene,place,bytes,output_name+"-"+std::to_string(scene)+".pcm",false);
        for(unsigned p: {0u,8u,16u,32u,40u,95u}) {
            fx(2,p,bytes,"-",false);
            fx(2,p,bytes,"-",true);
        }
#else
        synth(bytes,channels,output_name+".pcm",false);
        synth(bytes,channels,"-",true);
#endif
        return 0;
    }
#ifdef DEVICE_ORBIT
    if(job=="orbit-stock-off") {
        orbit_stock_available=true;
        DEVICE_SHOWN(place,OP1F_SHOWN_UP);
        frame();
        assert(std::strcmp(current_picture,"orbit_off.svg")==0 && !visibility["stockFxOff"]);
        DEVICE_SHOWN(place,OP1F_SHOWN_UP|OP1F_SHOWN_OFF);frame(1);
        assert(visibility["stockFxOff"]);
        DEVICE_SHOWN(place,OP1F_SHOWN_UP);frame();
        assert(!visibility["stockFxOff"]);
        std::puts("Orbit stock FX Off group: on, off under Shift, on.");
        return 0;
    }
    if(job=="orbit-space") { orbit_space(bytes,output_name); return 0; }
    if(job=="orbit-modes") {
        const int base_words[4]={words[0],words[1],words[2],words[3]};
        const int alternatives[2][4]={{9400,21700,24200,13800},{5300,32100,31400,21600}};
        const unsigned shift[2][3]={{44,62,64},{86,49,48}};
        for(unsigned m=0;m<3;++m) {
            if(m) {
                for(unsigned w=0;w<4;++w) words[w]=alternatives[m-1][w];
                const unsigned code=shift[m-1][0] | (shift[m-1][1]<<7) |
                                    (shift[m-1][2]<<14) | (m<<21);
                kept[loc(OP1F_KEEP_MASTER,0,"orbit_motion")]=std::to_string(code);
                DEVICE_CHANGED(OP1F_KEEP_MASTER,0,OP1F_KEPT_LOADED);
                frame();
            } else {
                std::copy(base_words,base_words+4,words);
            }
            fx(1,16,bytes,output_name+"-"+std::to_string(m)+".pcm",false);
        }
        return 0;
    }
#endif
#ifdef IS_EFFECT
    if(job=="chain") {chain_file(bytes,output_name);return 0;}
#endif
    if(job=="short") {
#ifndef IS_EFFECT
        synth(bytes,channels,output_name,false);
#endif
        return 0;
    }
#ifdef DEVICE_VIRUS
    if(job=="virus-resonance") { virus_resonance(bytes,output_name); return 0; }
#endif
#ifdef DEVICE_WAVE
    if(job=="wave-library") { wave_library(bytes,output_name); return 0; }
#endif

#ifdef DEVICE_PULSAR
    if(job=="restart") {
        const auto before=synth_probe(bytes,channels);
        assert(!before);
        tape.data=tape_data.data();tape.room=529200;tape.dropped=unsigned(tape_data.size());
        for(unsigned k=0;k<20;++k)frame();
        const auto after=synth_probe(bytes,channels);
        assert(after>0);
        std::printf("Pulsar late restore snapshot: silent before API published the cut, audible after\n");
        return 0;
    }
#endif
#ifdef DEVICE_OPTIC
    if(job=="optic-folders" || job=="optic-folders-restart") {
        audition_folder=folder/"Optic Auditions";
        folder/="Optic Samples";
        optic_folders(bytes,job=="optic-folders-restart");
        return 0;
    }
    if(job=="optic-discs") {
        DEVICE_SHOWN(0,OP1F_SHOWN_UP);
        frame();
        optic_discs(bytes);
        return 0;
    }
    if(job=="optic-library") {
        assert(std::distance(fs::directory_iterator(folder),fs::directory_iterator{})==52);
        DEVICE_SHOWN(0,OP1F_SHOWN_UP);
        frame();
        optic_library(bytes);
        return 0;
    }
    if(job=="optic-restart") {
        kept[loc(OP1F_KEEP_SYNTH,0,"optic_instrument")]="\"Prism Tines.sfz\"";
        const auto previous=optic_note(bytes);
        DEVICE_SHOWN(0,OP1F_SHOWN_UP);
        optic_memory_after=12*17;
        for(unsigned k=0;k<6;++k)frame();
        assert(!optic_reads);
        for(unsigned k=0;k<24;++k)frame();
        const auto restored=optic_note(bytes);
        assert(previous!=restored && optic_reads==7);
        std::puts("Optic fresh-session recall waited for the RAM grant, then loaded the SFZ map and all six WAVs");
        return 0;
    }
#endif
    drawing=1;
    DEVICE_SHOWN(place,OP1F_SHOWN_UP);
    std::puts("FRAME\tmain");
    for(unsigned k=0;k<46;++k)frame();
#if defined(DEVICE_ORBIT)
    animate_orbit(bytes,460);frame();
#elif !defined(IS_EFFECT)
    synth_probe(bytes,channels);frame();
#endif
    std::puts("FRAME\tshift");
    frame(1);
#if defined(DEVICE_WAVE) || defined(DEVICE_PULSAR)
    std::puts("FRAME\tbrowser");
    click(54);
    for(unsigned k=0;k<(job=="user" ? BROWSER_FACTORY : 2);++k)turn(0,1024);
    const auto previous=kept;
    std::puts("FRAME\tcancelled");
    click(57);
    assert(kept==previous);
    click(54);
    for(unsigned k=0;k<BROWSER_FACTORY;++k)turn(0,1024);
    std::puts("FRAME\tfile");
    click(54);
    frame();
#if defined(DEVICE_WAVE)
    assert(!visibility["ppgBank0"] && !visibility["waveOverview"]);
    for(unsigned i=0;i<5;++i)frame();
    assert(visibility["waveOverview"] && overview_moves==5*24);
    turn(0,1024);
    assert(overview_moves==5*24);
#endif
    const auto saved=kept;
    assert(saved!=previous);
    const auto file_audio=synth_probe(bytes,channels);
    assert(file_audio);
    frame();
    // Model a saved preset reload in the same slot from the kept JSON.
#if defined(DEVICE_WAVE)
    std::puts("FRAME\tfactory-reload");
#endif
    kept=previous;DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);frame();
#if defined(DEVICE_WAVE)
    assert(visibility["ppgBank0"] && !visibility["waveOverview"]);
#endif
    kept=saved;DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);frame();
    assert(synth_probe(bytes,channels)==file_audio);
    std::puts("RECEIPT\tWAV backed preset reopened with identical audio fingerprint");
#if defined(DEVICE_WAVE)
    for (unsigned i=0;i<5;++i) frame();
    assert(visibility["waveOverview"] && overview_moves==2*5*24);
    for(const char* label:{"rise","cycle","fall"}) {
        std::printf("FRAME\t%s\n",label);
        click(55);
        assert(text_log["ppgText1"]==label);
        assert(rise_arrow==(std::strcmp(label,"fall")!=0));
        assert(fall_arrow==(std::strcmp(label,"rise")!=0));
    }
    std::puts("FRAME\tmotion-max");
    effective[1]=32767;
    click(55);click(55);
    assert(text_log["ppgText1"]=="cycle" && rise_arrow && fall_arrow);
    assert(sweep_top>=88 && sweep_bottom<=148 && sweep_bottom-sweep_top>=50);
#ifdef DEVICE_DRIVE
    std::puts("FRAME\tdrive");
    turn(0,45*1024,1);
    assert(visibility["driveTab"] && !visibility["mainPosition"] && text_log[drive_number]=="45");
#endif
#endif
#if defined(DEVICE_PULSAR)
    std::puts("FRAME\tdrop");
    click(11);
    for(unsigned k=0;k<40;++k)frame();
    assert(words[6]==3);
    assert(tape.dropped>0);
    assert(synth_probe(bytes,channels)>0);
    std::puts("RECEIPT\tLift and Drop events led to audible tape Pulse");
    const auto unity=synth_probe(bytes,channels);
    std::puts("FRAME\tgain");
    turn(3,25*1024,1);
    const auto trim_key=loc(OP1F_KEEP_SYNTH,0,"pulsar_tape_gain");
    assert(kept[trim_key]=="75" && text_log["v3"]=="75");
    assert(visibility["tab3"] && !visibility["main3"]);
    assert(synth_probe(bytes,channels)>unity*13/10);
    std::puts("RECEIPT\tTape trim 50 to 75 reached a separate kept value and raised audio level");
    std::puts("FRAME\tcloud");
    click(56);
    assert(words[5]==2);
    assert(text_log["mode"]=="cloud");
    assert(synth_probe(bytes,channels)>0);
    frame(1);
    const auto scan=words[4];
    turn(0,-512,1);turn(0,-512,1);
    assert(words[4]==scan-328);
    assert(visibility["tab0"] && visibility["tab3"] && !visibility["main0"]);
    click(54);
    for(unsigned n=0;n<4;++n) turn(0,-1024);
    assert(text_log["bName"]=="oscillator");
    click(54);
    assert(words[5]==0 && text_log["source"]=="oscillator");
    click(56);
    assert(words[5]==0);
#endif
#elif defined(DEVICE_AMPIG)
    std::puts("FRAME\tvalve");
    click(54);click(54);click(54);
    std::puts("FRAME\tdiode");
    click(54);
    std::puts("FRAME\tstarved");
    click(54);
    std::puts("FRAME\tfast");
    click(55);
    std::puts("FRAME\tslow");
    click(55);
    std::puts("FRAME\tflow");
    click(55);
#elif defined(DEVICE_BARK)
    std::puts("FRAME\tsteel");
    click(55);click(55);
#elif defined(DEVICE_ORBIT)
    assert(visibility["orbitSine"] && !visibility["orbitTriangle"] && !visibility["orbitSlip"]);
    std::puts("FRAME\ttriangle");
    click(54);
    assert(!visibility["orbitSine"] && visibility["orbitTriangle"] && !visibility["orbitSlip"]);
    std::puts("FRAME\tslip");
    click(54);
    assert(!visibility["orbitSine"] && !visibility["orbitTriangle"] && visibility["orbitSlip"]);
    assert(!text_log.count("mode"));
    std::puts("FRAME\tslip-shift");
    turn(0,1024,1);
    effective[0]=27000;effective[2]=9300;
    animate_orbit(bytes,620);frame(1);
    assert(words[0]!=effective[0]);
    assert(visibility["shift"] && !visibility["main0"] && !visibility["main2"] && !visibility["main3"]);
    std::puts("FRAME\tfx-off");
    DEVICE_SHOWN(place,OP1F_SHOWN_UP|OP1F_SHOWN_OFF);frame();
    assert(visibility["fxOff"]);
    std::puts("FRAME\tfx-on");
    DEVICE_SHOWN(place,OP1F_SHOWN_UP);frame();
    assert(!visibility["fxOff"]);
#elif defined(DEVICE_VIRUS)
    const auto classic=synth_probe(bytes,channels);
    const int spread=effective[1];
    effective[1]=32767;
    assert(synth_probe(bytes,channels)!=classic);
    effective[1]=spread;
    assert(visibility["shift"] && !visibility["main0"] && !visibility["main3"]);
    std::puts("FRAME\tstack");
    click(54);
    assert(kept[loc(OP1F_KEEP_SYNTH,0,"virus_stack")]=="1");
    const auto stack=synth_probe(bytes,channels);
    kept[loc(OP1F_KEEP_SYNTH,0,"virus_stack")]="0";
    DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
    frame();
    assert(stack!=synth_probe(bytes,channels));
    kept[loc(OP1F_KEEP_SYNTH,0,"virus_stack")]="1";
    DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);
    frame();synth_probe(bytes,channels);frame();
    std::puts("FRAME\tresonance");
    effective[6]=32767;
    synth_probe(bytes,channels);frame(1);
    assert(text_log["v2"]=="99");
#ifdef DEVICE_ENV_GAUGE
    assert(!visibility["value3"] && !visibility["main3"] && visibility["shift"]);
    std::puts("FRAME\tenv-left");
    effective[7]=-16384;
    frame(1);
    assert(gauge_rotation[0]>250 && gauge_rotation[0]<280 && gauge_rotation[1]<-980);
    std::puts("FRAME\tenv-center");
    effective[7]=0;
    frame(1);
    assert(gauge_rotation[0]==1024 && gauge_rotation[1]==0);
    std::puts("FRAME\tenv-right");
    effective[7]=16383;
    frame(1);
    assert(gauge_rotation[0]>250 && gauge_rotation[0]<280 && gauge_rotation[1]>980);
    assert(words[7]!=effective[7]);
    std::puts("FRAME\tenv-main");
    frame();
    assert(visibility["value3"] && visibility["main3"] && !visibility["shift"]);
    std::puts("RECEIPT\tVirus signed Filter Env needle: -75 degrees, centered, +75 degrees, main Drive restored");
#endif
#elif defined(DEVICE_OPTIC)
    assert(text_log["l0"]=="colour" && text_log["l1"]=="age" &&
           text_log["l2"]=="warp" && text_log["l3"]=="bloom");
    assert(visibility["shift"] && !visibility["main1"] && !visibility["main2"] && !visibility["main3"]);
    assert(text_log["v0"].size()==2 && text_log["v3"].size()==2);
#ifdef DEVICE_DRIVE
    std::puts("FRAME\tdrive");
    turn(0,45*1024,1);
    assert(!visibility["main0"] && text_log[drive_number]=="45" && text_log["s0"]=="drive");
    std::puts("FRAME\tdrive-clean");
    turn(0,-128*1024,1);
#endif
    optic_run(bytes,output_name+".pcm");
#endif
    std::printf("PICTURE\t%s\n",current_picture?current_picture:"");
}
