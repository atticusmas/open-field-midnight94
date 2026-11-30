#include "build_r6e_card.h"
#include "core/ppg_duty.hpp"
#include "tables.hpp"
#include "user_banks.hpp"
#include "../../common/sample_shelf.hpp"
#include "../../common/kept_drive.hpp"

extern "C" int ppg_v2_read_fast_q30(unsigned, unsigned, unsigned, unsigned, unsigned);
extern "C" const Op1fCard op1f_card_wave OP1F_NAMED("op1f_card_wave");

namespace {
using u32 = unsigned;
constexpr u32 edge = 15u << 16;
constexpr u32 blue = OP1F_COLOUR(0x7c,0xaa,0xcb), red = OP1F_COLOUR(0xcc,0x1f,0x00);
constexpr u32 ochre = OP1F_COLOUR(0xb2,0x88,0x59);
constexpr u32 ink = OP1F_COLOUR(0xcd,0xd0,0xc2), backdrop = OP1F_COLOUR(8,11,14);
constexpr u32 label_colors[] = {OP1F_COLOUR(0x4c,0x7d,0xa8),ochre,ink,red};
constexpr const char* names[] = {"position","sweep","cutoff","twin"};
constexpr const char* shift_names[] = {"drive","pulse","resonance"};
constexpr const char* shift_ids[] = {"driveLabel","pulseLabel","resoLabel"};
constexpr char banks[8][7] = {"hollow","glass","metal","reed","choir","pulse","octave","broken"};
constexpr u32 motion_of[] = {0,0,1,0,2};
constexpr int motion_preset[] = {0,2,4};
constexpr const char* motion_names[] = {"fall","rise","cycle"};
constexpr char value_ids[4][12] = {"ppgText4","ppgText5","ppgText6","ppgText7"};
constexpr char label_ids[4][12] = {"ppgText0","ppgText1","ppgText2","ppgText3"};
static void* document;
static void* layers[8];
static void* overview;
static int last_bank = -1, last_pick = -1;
static const unsigned char* last_file;
static bool bank_title_set;
static void* drive_tab;
static void* main_position;
static void* pulse_tab;
static void* resonance_tab;
static void* main_sweep;
static void* main_cutoff;
static void* browser;
static bool prior_shift;
static volatile bool picker_up;
static bool picker;
static unsigned pick;
static int encoder_rest;
static field_ui::Gestures gestures;
static field_pcm::Shelf<20,36864,true> shelf;
static char requested[8][40];
static const unsigned char* volatile selected[8];
static unsigned reload = 255;
static bool disk_seen;
static const char* const file_key = "wave_file";
static bool picture_failed, stood;
static u32 last_picture_attempt;
static volatile u32 shown_slot = 8, shown_flags;
static field_ui::PanelTurns turns;
static field_ui::KeptDrive drive("wave_drive");

struct Point { int x,y; };
struct SampleAt { int x; u32 phase; };
constexpr SampleAt trace[] = {
#include "core/field-trial/ppg_trace_coordinates.inc"
};
constexpr unsigned trace_last = sizeof(trace) / sizeof(trace[0]) - 1;
constexpr unsigned trace_points = trace_last / 2 + 1 + (trace_last & 1u);
constexpr u32 overview_frames[] = {15u<<16,12u<<16,9u<<16,3u<<16,0};
constexpr unsigned overview_rows = sizeof(overview_frames)/sizeof(overview_frames[0]);
constexpr unsigned overview_segments = 24;
static_assert(trace_last == 3 * overview_segments,"Wave overview uses every third trace point");
static void* overview_nodes[overview_rows][overview_segments];
static unsigned overview_row;
struct WaveTrace {
    u32 bank = 8, frame = 0, pulse = 0;
    const unsigned char* file = nullptr;
    Point samples[trace_points]{};
    Point mark_top{}, mark_bottom{};
};
static WaveTrace primary_trace, twin_trace;
constexpr unsigned unavailable = 100, unset = 101;
static unsigned last_values[4] = {unset,unset,unset,unset};
static const char* last_labels[4];

u32 fold(u32 x) {
    if (x >= 2 * edge) x -= 2 * edge;
    return x > edge ? 2 * edge - x : x;
}
Point plane(u32 frame) {
    const int at = static_cast<int>(frame >> 2);
    return {106*1024 + ((4762*at+8192)>>14),151*1024 - ((5222*at+8192)>>14)};
}
int px(int units,int center,int scale) {
    const int anchor = center*1024;
    return (anchor+((units-anchor)*scale+512)/1024+512)>>10;
}
Point screen(Point p) {
    return {px(p.x,224,1147),px(p.y,110,1106)};
}
void update_overview(const unsigned char* file) {
    if (!overview || !file || overview_row==overview_rows) return;
    const unsigned row=overview_row++;
    const u32 frame=overview_frames[row];
    const Point base=plane(frame);
    Point previous{};
    for (unsigned n=0; n<=overview_segments; ++n) {
        const auto& at=trace[n*3];
        const int sample=wave_user_read(file,frame,at.phase);
        const Point next=screen({base.x+at.x,base.y-(((sample>>10)*19)>>10)});
        if (n) {
            auto& node=overview_nodes[row][n-1];
            if (!node) {
                const char id[]={'w','b',char('0'+row),char('a'+n-1),0};
                node=op1f_node(document,id);
            }
            // Give a four-pixel segment the direction and length of this span.
            const int matrix[]={(next.x-previous.x)*256,(next.y-previous.y)*256,0,
                                0,1024,0,previous.x*1024,previous.y*1024,1024};
            if (node) op1f_move(node,matrix);
        }
        previous=next;
    }
    if (overview_row==overview_rows) field_ui::show(overview,true);
}
void draw_wave(void* canvas, WaveTrace& cached, u32 bank, u32 frame, u32 pulse, u32 color, const unsigned char* file) {
    if (cached.bank!=bank || cached.frame!=frame || cached.pulse!=pulse || cached.file!=file) {
        const Point base=plane(frame);
        const auto duty=ppg_reader::make_duty(pulse<<15);
        for (unsigned i=0; i<trace_points; ++i) {
            const auto& at=trace[i+1==trace_points ? trace_last : i*2];
            const auto phase=ppg_reader::map_duty(at.phase,duty);
            const int s=file ? wave_user_read(file,frame,phase)
                             : ppg_v2_read_fast_q30(bank,0,frame,phase,0);
            cached.samples[i]=screen({base.x+at.x,base.y-(((s>>10)*19)>>10)});
        }
        cached.mark_top=screen({base.x-5*1024,base.y-1024});
        cached.mark_bottom=screen({base.x-5*1024,base.y+1024});
        cached.bank=bank;
        cached.frame=frame;
        cached.pulse=pulse;
        cached.file=file;
    }
    Point previous=cached.samples[0];
    for (unsigned i=1; i<trace_points; ++i) {
        const Point next=cached.samples[i];
        op1f_paint_line(canvas,previous.x,previous.y,next.x,next.y,2,color);
        previous=next;
    }
    op1f_paint_line(canvas,cached.mark_top.x,cached.mark_top.y,cached.mark_bottom.x,cached.mark_bottom.y,3,color);
}
void sweep_end(void* canvas, int x, int y, int direction) {
    if (!direction) {
        op1f_paint_line(canvas,x-3,y,x+3,y,2,ochre);
        return;
    }
    const int tip=y+direction*4;
    op1f_paint_line(canvas,x,y,x,tip,1,ochre);
    op1f_paint_line(canvas,x-3,y,x,tip,1,ochre);
    op1f_paint_line(canvas,x,tip,x+3,y,1,ochre);
}
int sweep_y(u32 frame) {
    // Compress the perspective to leave room under the large Position value.
    return 118+(screen(plane(frame)).y-113)*5/8;
}
void draw_sweep(void* canvas, u32 frame, u32 control, unsigned motion) {
    const u32 distance=60*((control*control+16384u)>>15);
    if (!distance) return;
    const u32 limit=frame+distance, end=fold(limit);
    const int a=sweep_y(limit>=2*edge?0:(frame<end?frame:end));
    const int b=sweep_y(limit>=edge?edge:(frame>end?frame:end));
    constexpr int x=69;
    op1f_paint_line(canvas,x,a,x,b,1,ochre);
    sweep_end(canvas,x,b,motion==0?0:-1);
    sweep_end(canvas,x,a,motion==1?0:1);
}
void attach(u32 now) {
    if (!document) {
        if (picture_failed && now-last_picture_attempt<500) return;
        last_picture_attempt=now;
        document=op1f_picture(&op1f_card_wave,"wave.svg");
        picture_failed=!document;
        if (!document) return;

        char id[]="ppgBank0";
        for (unsigned i=0; i<8; ++i) {
            id[7]=static_cast<char>('0'+i);
            layers[i]=op1f_node(document,id);
            field_ui::show(layers[i],i==0);
        }
        overview=op1f_node(document,"waveOverview");
        drive_tab=op1f_node(document,"driveTab");
        main_position=op1f_node(document,"mainPosition");
        pulse_tab=op1f_node(document,"pulseTab");
        resonance_tab=op1f_node(document,"resoTab");
        main_sweep=op1f_node(document,"mainSweep");
        main_cutoff=op1f_node(document,"mainCutoff");
        browser=op1f_node(document,"waveBrowser");
        field_ui::show(overview,false);
        field_ui::show(drive_tab,false);
        field_ui::show(pulse_tab,false);
        field_ui::show(resonance_tab,false);
        field_ui::show(browser,false);
    }
    if (!stood) stood=op1f_page_stand_in(&op1f_card_wave,0,document)!=0;
}
void centered_text(void* canvas, int x, int y, const char* text, u32 color, int scale) {
    const int width=op1f_paint_text(nullptr,0,0,text,color,scale);
    op1f_paint_text(canvas,x-width/2,y,text,color,scale);
}
void parameter_label(void* canvas, unsigned axis, bool tab, const char* label) {
    const bool left=axis<2, top=(axis&1u)==0;
    const unsigned align=tab?OP1F_CENTRE:left?OP1F_LEFT:OP1F_RIGHT;
    if (document && last_labels[axis]!=label &&
        op1f_text_set(document,tab?shift_ids[axis]:label_ids[axis],label,0,align))
        last_labels[axis]=label;
    if (!canvas || (stood && last_labels[axis]==label)) return;

    const int y=top?12:158;
    if (tab) {
        const int x=left?10:356, width=left?69:114;
        op1f_paint_box(canvas,x,y-8,width,22,label_colors[axis]);
        centered_text(canvas,x+width/2,y,label,field_ui::dark,1);
    } else {
        const u32 color=label_colors[axis];
        const int width=op1f_paint_text(nullptr,0,0,label,color,1);
        op1f_paint_box(canvas,left?10:397,y-3,73,13,stood?backdrop:0);
        op1f_paint_text(canvas,left?13:467-width,y,label,color,1);
    }
}
void parameter_value(void* canvas, unsigned axis, unsigned value) {
    if (stood && last_values[axis]==value) return;
    char text[]="--";
    if (value!=unavailable) field_ui::digits(value,text);
    const bool left=axis<2;
    if (document && last_values[axis]!=value &&
        op1f_text_set(document,value_ids[axis],text,0,left?OP1F_LEFT:OP1F_RIGHT))
        last_values[axis]=value;
    if (canvas && (!stood || last_values[axis]!=value)) {
        const int y=(axis&1u)?177:33;
        op1f_paint_box(canvas,left?10:392,y,78,35,stood?backdrop:0);
        op1f_paint_text(canvas,left?13:412,y,text,ink,5);
    }
}
void draw_picker(void* canvas) {
    if (stood && last_pick==int(pick)) return;
    char label[40];
    const char* name=pick<8?banks[pick]:shelf.entries[pick-8].name;
    const char* title=field_pcm::display_name(name,label);
    const char* source=pick<8?"factory":"user / 64 frames";
    constexpr char help[]="blue select   /   red back";
    if (document && last_pick!=int(pick) &&
        op1f_text_set(document,"pickerTitle","wave banks",0,OP1F_CENTRE) &&
        op1f_text_set(document,"pickerName",title,332,OP1F_CENTRE) &&
        op1f_text_set(document,"pickerSource",source,0,OP1F_CENTRE) &&
        op1f_text_set(document,"pickerHelp",help,0,OP1F_CENTRE))
        last_pick=int(pick);
    if (canvas && (!stood || last_pick!=int(pick))) {
        op1f_paint_box(canvas,55,50,370,120,OP1F_COLOUR(16,24,32));
        op1f_paint_box(canvas,72,81,336,44,OP1F_COLOUR(33,50,61));
        centered_text(canvas,240,63,"wave banks",blue,1);
        centered_text(canvas,240,96,title,field_ui::cream,1);
        centered_text(canvas,240,133,source,field_ui::grey,1);
        centered_text(canvas,240,149,help,field_ui::cream,1);
    }
}
void draw_bank(void* canvas, unsigned slot, unsigned bank, const unsigned char* file) {
    if (document && (int(bank)!=last_bank || file!=last_file)) {
        for (unsigned i=0;i<8;++i) field_ui::show(layers[i],!file && i==bank);
        if (file!=last_file) {
            field_ui::show(overview,false);
            overview_row=0;
        }
        last_bank=int(bank);
        last_file=file;
        bank_title_set=false;
    }
    if (stood && bank_title_set) return;
    char label[40];
    const char* title=field_pcm::display_name(file?requested[slot]:banks[bank],label);
    if (document && !bank_title_set)
        bank_title_set=op1f_text_set(document,"bankName",title,294,OP1F_CENTRE)!=0;
    // The base writes its own engine name on the blank stand-in.
    if (canvas && stood && !bank_title_set) centered_text(canvas,240,24,title,ink,1);
}
void refresh_files() {
    const unsigned count = shelf.size;
    shelf.frame(&op1f_card_wave,2,0);
    const unsigned changes = reload;
    reload = 0;
    for (unsigned i=0;i<8;++i) {
        if (changes & (1u<<i)) {
            requested[i][0]=0;
            field_pcm::kept_name(&op1f_card_wave,i,file_key,requested[i]);
        }
        if (count!=shelf.size || (changes & (1u<<i))) {
            const auto* e=shelf.find(requested[i]);
            selected[i]=e?e->wave.data:nullptr;
        }
    }
}
void set_picker(bool open) {
    picker=picker_up=open;
    last_pick=-1;
    encoder_rest=0;
    field_ui::show(browser,open);
}
void apply_gestures(unsigned slot) {
    field_ui::Gesture e{};
    while (gestures.pop(e)) {
        if (e.lane==0) {
            if (!picker) {
                int bank=0;
                op1f_param_get(&op1f_card_wave,0,slot,4,&bank);
                pick=unsigned(field_dsp::clamp(bank,0,7));
                for (unsigned i=0;i<shelf.size;++i)
                    if (field_pcm::equal(shelf.entries[i].name,requested[slot])) pick=8+i;
                set_picker(true);
            } else {
                const char* name=pick>=8 ? shelf.entries[pick-8].name : nullptr;
                if (field_pcm::store_name(&op1f_card_wave,slot,file_key,name)) {
                    if (pick<8) op1f_param_set(&op1f_card_wave,0,slot,4,int(pick));
                    reload |= 1u << slot;
                    set_picker(false);
                }
            }
        } else if (e.lane==1 && picker) {
            set_picker(false);
        } else if (e.lane==2 && picker) {
            pick=field_ui::browse(pick,8+shelf.size,e.delta,encoder_rest);
        } else if (e.lane==3 && !picker) {
            int mode=0;
            if (!op1f_param_get(&op1f_card_wave,0,slot,7,&mode) && mode>=0 && mode<5)
                op1f_param_set(&op1f_card_wave,0,slot,7,motion_preset[motion_of[mode]==2?0:motion_of[mode]+1]);
        }
    }
}
}
const unsigned char* wave_user_bank(unsigned slot) { return slot<8 ? selected[slot] : nullptr; }
int wave_drive(unsigned slot) { return drive.value(slot); }

extern "C" void wave_changed(unsigned where,unsigned slot,unsigned how) OP1F_NAMED("wave_changed");
extern "C" void wave_changed(unsigned where,unsigned slot,unsigned how) {
    drive.changed(where,slot,how);
    if (where==OP1F_KEEP_SYNTH && slot<8 && how!=OP1F_KEPT_SAVED) reload |= 1u<<slot;
}
extern "C" void wave_shown(unsigned slot,unsigned flags) OP1F_NAMED("wave_shown");
extern "C" void wave_shown(unsigned slot,unsigned flags) {
    const bool active=field_ui::active(flags);
    if (!active || slot!=shown_slot) {
        gestures.clear();
        picker=picker_up=false;
        last_pick=-1;
    }
    shown_slot=slot;
    shown_flags=flags;
    turns.shown(slot,flags);
}
extern "C" int wave_input(const Op1fInput* e) OP1F_NAMED("wave_input");
extern "C" int wave_input(const Op1fInput* e) {
    if (!e || e->bytes<40 || e->thread!=OP1F_KEY_THREAD || !e->mine ||
        shown_slot>=8 || !field_ui::active(shown_flags)) return 0;
    if (e->what==OP1F_UP) return 1; // Only the ups of downs this card took.
    if (!e->shift && e->what==OP1F_DOWN && e->key==54) {
        if (gestures.push(0)) picker_up=true;
        return 1;
    }
    if (picker_up) {
        if (e->what==OP1F_TURN && e->key<4) {
            if (e->key==0) gestures.push(2,e->turn);
            return 1;
        }
        if (e->what==OP1F_DOWN && (e->key==57 || e->key==6)) {
            gestures.push(1);
            return 1;
        }
        return 0;
    }
    if (!e->shift && e->what==OP1F_DOWN && e->key==55) {
        gestures.push(3);
        return 1;
    }
    if (e->what!=OP1F_TURN || e->key>=4) return 0;
    const unsigned lane=e->shift && e->key<3 ? e->key+4 : e->key;
    return turns.take(*e,lane);
}
extern "C" void wave_frame(const Op1fFrame* now) OP1F_NAMED("wave_frame");
extern "C" void wave_frame(const Op1fFrame* now) {
    if (!now || now->bytes<40) return;
    if (now->disk) { disk_seen=true; return; }
    drive.restore(&op1f_card_wave);
    const bool ready=wave_tables_ready()!=nullptr;
    wave_tables_frame();
    if (disk_seen) { shelf.rescan(); disk_seen=false; }
    // Do not overlap the initial factory expansion and file-I/O callbacks.
    if (ready || wave_tables_wait_expired()) refresh_files();
    const unsigned slot=shown_slot, flags=shown_flags;
    if (slot>=8 || !(flags&OP1F_SHOWN_UP) || now->page!=&op1f_card_wave) return;
    if (field_ui::active(flags)) {
        attach(now->ms);
        drive.apply(&op1f_card_wave,slot,turns);
        apply_gestures(slot);
    }
    void* canvas=now->canvas;
    field_ui::show(browser,picker);
    const bool shifted=now->shift!=0 && !picker;
    if (document && shifted!=prior_shift) {
        field_ui::show(drive_tab,shifted);
        field_ui::show(main_position,!shifted);
        field_ui::show(pulse_tab,shifted);
        field_ui::show(resonance_tab,shifted);
        field_ui::show(main_sweep,!shifted);
        field_ui::show(main_cutoff,!shifted);
        prior_shift=shifted;
    }
    if (picker) {
        draw_picker(canvas);
        return;
    }

    int values[8]{};
    bool available[8];
    for (unsigned i=0; i<8; ++i) {
        const bool continuous=i!=4 && i!=7;
        available[i]=(continuous && op1f_param_heard(&op1f_card_wave,0,slot,i,&values[i])==0) ||
                     op1f_param_get(&op1f_card_wave,0,slot,i,&values[i])==0;
    }
    const bool motion_known=available[7] && values[7]>=0 && values[7]<5;
    const unsigned motion=motion_known?motion_of[values[7]]:0;
    for (unsigned axis=0;axis<4;++axis) {
        const bool tab=shifted && axis<3;
        const char* label=names[axis];
        if (tab) label=shift_names[axis];
        else if (axis==1 && motion_known) label=motion_names[motion];
        parameter_label(canvas,axis,tab,label);

        const unsigned lane=tab && axis!=0?axis+4:axis;
        unsigned value=available[lane]?field_ui::percent(values[lane]):unavailable;
        if (tab && axis==0) value=field_ui::percent(drive.value(slot));
        parameter_value(canvas,axis,value);
    }

    const auto* file=wave_user_bank(slot);
    const unsigned bank=unsigned(field_dsp::clamp(values[4],0,7));
    if (available[4] || file) draw_bank(canvas,slot,bank,file);
    if (!canvas) return;
    // Spread file-switch work over frames. Position, Twin and PWM never
    // invalidate the neutral background, just the live coloured traces.
    update_overview(file);
    const unsigned pulse=unsigned(field_dsp::unit(values[5]));
    const unsigned position=unsigned(field_dsp::unit(values[0]));
    const unsigned sweep=unsigned(field_dsp::unit(values[1]));
    const u32 frame=position==32767 ? edge : 30*position;
    if (available[0] && available[5] && ((ready && available[4]) || file)) {
        const auto twin=unsigned(field_dsp::unit(values[3]));
        if (available[3] && twin) draw_wave(canvas,twin_trace,bank,fold(frame+8*twin),pulse,red,file);
        draw_wave(canvas,primary_trace,bank,frame,pulse,blue,file);
    }
    if (available[0] && available[1] && motion_known) draw_sweep(canvas,frame,sweep,motion);
    if (available[2] && available[6]) {
        const int knee=352+((field_dsp::unit(values[2])*56)>>15);
        const int peak=109-((field_dsp::unit(values[6])*23)>>15);
        op1f_paint_line(canvas,349,109,knee,peak,1,field_ui::grey);
        op1f_paint_line(canvas,knee,peak,425,132,1,field_ui::grey);
    }
    if (flags&OP1F_SHOWN_OFF) op1f_paint_text(canvas,164,103,"switched off",red,2);
    else if (requested[slot][0] && !file && !shelf.scanning && shelf.scanned)
        op1f_paint_text(canvas,310,145,"bank missing",ochre,1);
}
