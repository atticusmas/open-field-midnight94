#include "build_r6e_card.h"
#include "../../common/kept_drive.hpp"
#include "../../common/sample_shelf.hpp"
#include "../../common/voice_drive.hpp"
#include "reader.hpp"

extern "C" const Op1fCard op1f_card_optic OP1F_NAMED("op1f_card_optic");

#if defined(__bfin__)
// The target compiler clears aggregate reset state through this local helper.
extern "C" void* memset(void* pointer, int byte, __SIZE_TYPE__ size) {
    auto* out = static_cast<unsigned char*>(pointer);
    for (__SIZE_TYPE__ i = 0; i < size; ++i) out[i] = static_cast<unsigned char>(byte);
    return pointer;
}
#endif

namespace {
using namespace optic_sfz;
using optic_reader::Voice;
constexpr unsigned slots = 8, voices = 6, library_room = 32;
constexpr unsigned no_slot = slots;
enum Folder : unsigned { samples_folder, auditions_folder, folder_count };
constexpr int disc_step = 4681;  // The eight factory choices use the full saved knob word.
static_assert(sizeof(Voice) <= 128, "Optic voice memory request");
constexpr char keep_key[] = "optic_instrument";
const char* const disc_names[] = {
    "choir", "flute", "strings", "reeds", "hollow pipe", "wire chime", "nasal brass", "brittle glass"
};

struct Program {
    char name[40];
    Folder folder;
};
struct Bank {
    Instrument data;
    Program program;
    unsigned directory_revision;
    volatile unsigned epoch;
};
struct Load {
    Program program;
    volatile unsigned slot;
    unsigned side, next_file, used, started;
    bool manual, staged, parsed;
};
static Bank banks[2];
static unsigned epoch, revision, directory_revision;
static volatile unsigned source[slots];  // Bank 1 or 2. Zero selects the factory Disc word.
static volatile unsigned disc_lane[slots];  // Disc in the high half, unmodulated word in the low half.
static unsigned char* arena;
static Load work = {{},no_slot,0,0,0,0,false,false,false};
static Program wanted[slots], library[library_room];
static char map_text[map_bytes], browse_names[64 * 40];
static unsigned library_size, failed_slots;
static volatile unsigned invalidate_slots = 255, last_played = no_slot;
static field_ui::PanelTurns turns;
static field_ui::KeptDrive drive("optic_drive");
static bool list_dirty = true, disk_seen;
static const char* status;
static unsigned status_until;
static volatile unsigned seen_lane[voices], played_voice[voices], rendered, notes;
static unsigned shown = no_slot, shown_flags;

static volatile bool selector_keys;
static bool selector;
static unsigned pick;
static int residue;
static field_ui::Gestures gestures;

static void say(const char* message, unsigned now) {
    status = message;
    status_until = now + 3000;
}
static bool is_loading() { return work.slot < slots; }
static bool same_program(const Program& first, const Program& second) {
    return first.folder == second.folder && field_pcm::equal(first.name, second.name);
}

static Program kept_program(unsigned slot) {
    // Existing presets store only a filename. Keep that format for the
    // primary folder and use a prefix inside the saved value for auditions.
    char json[44]{};
    const int bytes = op1f_value_get(&op1f_card_optic, OP1F_KEEP_SYNTH, slot, keep_key, json, sizeof json);
    if (bytes < 3 || bytes >= int(sizeof json) || json[0] != '"' || json[bytes-1] != '"') return {};
    json[bytes-1] = 0;
    const bool audition = json[1] == '1' && json[2] == '/';
    const char* name = json + (audition ? 3 : 1);
    Program result{};
    if (field_pcm::filename(name,".sfz")) {
        copy(result.name,name);
        result.folder = audition ? auditions_folder : samples_folder;
    }
    return result;
}

static bool keep_program(unsigned slot, const Program* program) {
    if (!program || program->folder == samples_folder)
        return field_pcm::store_name(&op1f_card_optic,slot,keep_key,program ? program->name : nullptr);
    char json[44] = {'"','1','/'};
    unsigned at = 3;
    for (const char* c=program->name; *c && at<sizeof(json)-2; ++c) json[at++] = *c;
    json[at++] = '"';
    json[at] = 0;
    return op1f_value_set(&op1f_card_optic,OP1F_KEEP_SYNTH,slot,keep_key,json) >= 0;
}

static int find_bank(const Program& program) {
    if (!program.name[0]) return -1;
    for (unsigned i = 0; i < 2; ++i)
        if (banks[i].epoch && banks[i].directory_revision == directory_revision &&
            same_program(banks[i].program,program)) return int(i);
    return -1;
}
static void detach_bank(unsigned side) {
    // An old voice checks its latched epoch before every block. Publish the
    // invalidation before any file read can overwrite the retired buffer.
    const unsigned mask = op1f_mask();
    banks[side].epoch = 0;
    for (unsigned slot = 0; slot < slots; ++slot) if (source[slot] == side + 1) source[slot] = 0;
    op1f_unmask(mask);
}
static void attach_slot(unsigned slot, unsigned side) {
    source[slot] = side + 1;
    failed_slots &= ~(1u << slot);
    ++revision;
}
static void stop_load() { work.slot = no_slot; }
static void fail_load(const char* reason, unsigned now) {
    if (!work.manual) failed_slots |= 1u << work.slot;
    say(reason, now);
    stop_load();
}

static void start_load(unsigned slot, const Program& program, bool manual, unsigned now) {
    const int cached = find_bank(program);
    if (cached >= 0) {
        if (!manual || keep_program(slot,&program)) {
            wanted[slot] = program;
            attach_slot(slot, unsigned(cached));
            say("SFZ ready", now);
        } else say("could not save selection", now);
        return;
    }
    const unsigned old = source[slot];
    const unsigned side = old ? 2u - old : banks[0].epoch <= banks[1].epoch ? 0u : 1u;
    work.program = program;
    work.slot = slot;
    work.side = side;
    work.manual = manual;
    work.started = now;
    work.staged = work.parsed = false;
    work.next_file = work.used = 0;
    status = nullptr;
}

static const char* check_ranges(Instrument& data) {
    for (unsigned i = 0; i < data.count; ++i) {
        Region& r = data.regions[i];
        const auto& wav = data.samples[r.sample].wave;
        if (r.end == unset) r.end = wav.frames;
        else ++r.end;  // SFZ's end values are inclusive.
        if (r.end > wav.frames || r.offset >= r.end) return "sample bounds invalid";
        if (r.loop == continuous || r.loop == sustain) {
            if (r.loop_start == unset) r.loop_start = r.offset;
            if (r.loop_end == unset) r.loop_end = r.end;
            else ++r.loop_end;
            if (r.loop_start < r.offset || r.loop_end > r.end || r.loop_start >= r.loop_end)
                return "loop bounds invalid";
            if (r.loop_end - r.loop_start < 8) return "loop needs 8 samples";
        }
        r.scale = optic_reader::rate_scale(wav.rate, r.root);
    }
    return nullptr;
}

static void advance_load(unsigned now) {
    if (!arena) {
        arena = static_cast<unsigned char*>(op1f_memory(&op1f_card_optic, 1));
        // Base 49 clears large working-memory asks over many display frames.
        if (!arena) {
            if (now - work.started > 20000u) fail_load("SFZ RAM unavailable", now);
            return;
        }
    }
    if (!work.staged) { detach_bank(work.side); work.staged = true; }
    Bank& bank = banks[work.side];
    Instrument& data = bank.data;
    if (!work.parsed) {
        const int got = op1f_read(&op1f_card_optic,work.program.folder,work.program.name,map_text,sizeof map_text);
        if (got == OP1F_NOT_NOW) return;
        if (got <= 0) { fail_load(got == OP1F_TOO_LARGE ? "SFZ map over 16 KiB" : "SFZ map missing", now); return; }
        Parser parser(map_text, unsigned(got), data);
        if (const char* error = parser.parse()) { fail_load(error, now); return; }
        work.parsed = true;
        return;
    }
    if (work.next_file < data.files) {
        Sample& sample = data.samples[work.next_file];
        const unsigned remaining = arena_bytes - work.used;
        const unsigned room = remaining < wav_bytes ? remaining : wav_bytes;
        if (room < 44) { fail_load("SFZ exceeds 12 MiB", now); return; }
        auto* dst = arena + work.side * arena_bytes + work.used;
        const int got = op1f_read(&op1f_card_optic,work.program.folder,sample.name,dst,room);
        if (got == OP1F_NOT_NOW) return;
        if (got <= 0) {
            fail_load(got == OP1F_TOO_LARGE ? (room < wav_bytes ? "SFZ exceeds 12 MiB" : "WAV over 2 MiB") : "sample missing", now);
            return;
        }
        sample.wave = field_pcm::parse(dst, unsigned(got));
        if (!sample.wave.data) { fail_load("use mono/stereo PCM16", now); return; }
        work.used += (unsigned(got) + 3u) & ~3u;
        ++work.next_file;
        return;
    }
    if (const char* error = check_ranges(data)) { fail_load(error, now); return; }
    if (work.manual && !keep_program(work.slot,&work.program)) {
        fail_load("could not save selection", now);
        return;
    }
    bank.program = work.program;
    bank.directory_revision = directory_revision;
    wanted[work.slot] = work.program;
    if (++epoch == 0) ++epoch;
    const unsigned mask = op1f_mask();
    bank.epoch = epoch;
    attach_slot(work.slot, work.side);
    op1f_unmask(mask);
    say("SFZ ready", now);
    stop_load();
}

static void list_instruments() {
    if (!list_dirty) return;
    list_dirty = false;
    library_size = 0;
    for (unsigned folder=0; folder<folder_count; ++folder) {
        const int found = op1f_list(&op1f_card_optic,folder,browse_names,sizeof browse_names);
        if (found == OP1F_NOT_NOW) list_dirty = true;
        unsigned at = 0;
        for (int i=0; i<found && at<sizeof browse_names && library_size<library_room; ++i) {
            const unsigned start = at;
            while (at<sizeof browse_names && browse_names[at]) ++at;
            if (at==sizeof browse_names) break;
            ++at;
            const char* name = browse_names+start;
            if (field_pcm::filename(name,".sfz")) {
                auto& program = library[library_size++];
                copy(program.name,name);
                program.folder = Folder(folder);
            }
        }
    }
    if (pick >= optic_pcm::discs + library_size) pick = 0;
}

static void cache_disc(unsigned slot, int word) {
    const unsigned base = unsigned(field_dsp::unit(word));
    const unsigned disc = field_dsp::divide(base + disc_step / 2, disc_step);
    disc_lane[slot] = (disc << 16) | base;
}

static void restore_values() {
    const unsigned mask = op1f_mask();
    const unsigned changed = invalidate_slots;
    invalidate_slots = 0;
    op1f_unmask(mask);
    for (unsigned slot = 0; slot < slots; ++slot) if (changed & (1u << slot)) {
        int word = 0;
        if (op1f_param_get(&op1f_card_optic, 0, slot, 4, &word) == 0)
            cache_disc(slot, word);
        if (work.slot == slot) stop_load();
        wanted[slot] = kept_program(slot);
        failed_slots &= ~(1u << slot);
        const int cached = find_bank(wanted[slot]);
        source[slot] = cached < 0 ? 0u : unsigned(cached) + 1;
        ++revision;
    }
}
static void set_selector(bool open) { selector_keys = selector = open; residue = 0; }

static void selections(unsigned slot, unsigned now) {
    field_ui::Gesture g{};
    while (gestures.pop(g)) {
        if (g.lane == 1) {
            if (selector) set_selector(false);
            else if (is_loading() && work.manual) { stop_load(); say("load cancelled", now); }
        } else if (g.lane == 2) {
            if (selector) pick = field_ui::browse(pick, optic_pcm::discs + library_size, g.delta, residue);
        } else if (!is_loading()) {
            if (!selector) {
                pick = disc_lane[slot] >> 16;
                for (unsigned i = 0; i < library_size; ++i)
                    if (same_program(wanted[slot],library[i])) pick = optic_pcm::discs + i;
                set_selector(true);
            } else {
                if (pick < optic_pcm::discs) {
                    if (keep_program(slot,nullptr)) {
                        wanted[slot] = {};
                        source[slot] = 0;
                        const int word = int(pick) * disc_step;
                        if (!op1f_param_set(&op1f_card_optic, 0, slot, 4, word)) cache_disc(slot, word);
                        ++revision;
                    } else say("could not save selection", now);
                } else start_load(slot, library[pick - optic_pcm::discs], true, now);
                set_selector(false);
            }
        }
    }
}

struct Screen {
    void* picture;
    void* scratches[6];
    void* glow[3];
    void* tones[3];
    void* plate;
    void* browser;
    void* shift;
    void* main_labels[4];
    int digits[4];
    int choice, shown_pick;
    unsigned drawn_revision;
    bool stood, tried, prior_shift;
};
static Screen screen = {nullptr,{},{},{},nullptr,nullptr,nullptr,{},
                        {-1,-1,-1,-1},-1,-1,0,false,false,false};
static unsigned meter_seen[voices], meter_time[voices];
static unsigned previous_glow = ~0u, previous_wear = ~0u, previous_tone = ~0u;
static int previous_rotor;

static void attach() {
    Screen& s = screen;
    if (!s.tried) {
        s.tried = true;
        s.picture = op1f_picture(&op1f_card_optic,"optic.svg");
        if (!s.picture) return;
        s.plate = op1f_node(s.picture,"discArt");
        s.browser = op1f_node(s.picture,"browser");
        s.shift = op1f_node(s.picture,"shift");
        field_ui::show(s.shift,false);
        const char* const labels[] = {"colour","age","warp","bloom"};
        for (unsigned i = 0; i < 4; ++i) {
            char label[] = "l0", main[] = "main0";
            label[1] = main[4] = char('0' + i);
            s.main_labels[i] = op1f_node(s.picture,main);
            op1f_text_set(s.picture,label,labels[i],0,i < 2 ? OP1F_LEFT : OP1F_RIGHT);
        }
        field_ui::text(s.picture,"s0","drive");
        field_ui::text(s.picture,"s1","dust");
        field_ui::text(s.picture,"s2","flutter");
        field_ui::text(s.picture,"s3","bloom time");
        for (unsigned i = 0; i < 6; ++i) {
            char name[] = "scratch-0"; name[8] = char('0' + i);
            s.scratches[i] = op1f_node(s.picture,name);
        }
        for (unsigned i = 0; i < 3; ++i) {
            char ring[] = "glow0", tone[] = "tone0";
            ring[4] = tone[4] = char('0' + i);
            s.glow[i] = op1f_node(s.picture,ring);
            s.tones[i] = op1f_node(s.picture,tone);
        }
        field_ui::text(s.picture,"choiceTitle","optic discs");
        field_ui::text(s.picture,"choiceHelp","blue select   /   red back");
    }
    if (s.picture && !s.stood) s.stood = op1f_page_stand_in(&op1f_card_optic, 0, s.picture) != 0;
}

static void draw(const Op1fFrame& frame, unsigned slot) {
    auto& s = screen;
    int value[8]{};
    const bool shift = frame.shift && !selector;
    if (shift != s.prior_shift) {
        field_ui::show(s.shift,shift);
        for (auto* label : s.main_labels) field_ui::show(label,!shift);
        s.prior_shift = shift;
    }
    for (unsigned i = 0; i < 8; ++i) {
        if (i != 4) op1f_param_heard(&op1f_card_optic, 0, slot, i, &value[i]);
        value[i] = field_dsp::unit(value[i]);
    }
    for (unsigned i = 0; i < 4; ++i) {
        const int shown_value = !shift ? value[i] : i ? value[i + 4] : drive.value(slot);
        const int percent = int(field_ui::percent(shown_value));
        if (percent != s.digits[i]) {
            char id[] = "v0"; id[1] = char('0' + i);
            if (field_ui::number(s.picture,id,shown_value,i < 2)) s.digits[i] = percent;
        }
    }
    unsigned brightness = 0;
    int warp = 0;
    for (unsigned i = 0; i < voices; ++i) {
        const unsigned serial = seen_lane[i];
        const unsigned signal = played_voice[i];
        if (serial != meter_seen[i]) { meter_seen[i] = serial; meter_time[i] = frame.ms; }
        const unsigned age = frame.ms - meter_time[i];
        if (((signal >> 25) & 7u) != slot || age > 144u) continue;
        const unsigned level = signal & 255u;
        const unsigned aperture = (signal >> 8) & 255u;
        const unsigned light = (level + aperture) * (144u - age) >> 8;
        if (light > brightness) { brightness = light; warp = int((signal >> 16) & 511u) - 256; }
    }
    const unsigned wear = unsigned(field_dsp::unit(value[1] + (value[5] >> 1))) >> 12;
    if (wear != previous_wear) {
        for (unsigned i = 0; i < 6; ++i) field_ui::show(s.scratches[i], wear > i);
        previous_wear = wear;
    }
    const unsigned bloom = unsigned(field_dsp::mul(value[3], value[3]));
    const unsigned light = (bloom * (36u + brightness)) >> 15;
    const unsigned glow = light < 36 ? 0u : light < 69 ? 1u : light < 113 ? 2u : 3u;
    if (glow != previous_glow) {
        for (unsigned i = 0; i < 3; ++i) field_ui::show(s.glow[i], glow > i);
        previous_glow = glow;
    }
    const unsigned tone = unsigned(value[0]) * 3u >> 15;
    if (tone != previous_tone) {
        for (unsigned i = 0; i < 3; ++i) field_ui::show(s.tones[i], i == tone);
        previous_tone = tone;
    }
    const int tilt = (warp * value[2]) >> 17;
    if (s.plate && tilt != previous_rotor) {
        // The disc leans around its own spindle. The pickup stays fixed.
        const int matrix[9] = {1024,tilt,0,-tilt/2,1024,0,-108*tilt,216*(tilt/2),1024};
        op1f_move(s.plate,matrix);
        previous_rotor = tilt;
    }
    const unsigned active_source = source[slot];
    const int selected = active_source ? 8 : int(disc_lane[slot] >> 16);
    if (selected != s.choice || revision != s.drawn_revision) {
        char label[40];
        const char* name = active_source ? banks[active_source-1].program.name : disc_names[selected];
        field_ui::text(s.picture,"discName",field_pcm::display_name(name,label,".sfz"),294);
        s.choice = selected;
        s.drawn_revision = revision;
    }
    field_ui::show(s.browser,selector);
    if (selector && s.shown_pick != int(pick)) {
        char label[40];
        const Program* program = pick<optic_pcm::discs ? nullptr : &library[pick-optic_pcm::discs];
        const char* name = program ? program->name : disc_names[pick];
        field_ui::text(s.picture,"choiceName",field_pcm::display_name(name,label,".sfz"),356);
        field_ui::text(s.picture,"choiceKind",!program ? "factory disc" :
                       program->folder==auditions_folder ? "Optic Auditions" : "Optic Samples");
        s.shown_pick = int(pick);
    } else if (!selector) s.shown_pick = -1;
    if (!frame.canvas || selector) return;
    constexpr unsigned cream = OP1F_COLOUR(0xcd,0xd0,0xc2);
    constexpr unsigned blue = OP1F_COLOUR(0x72,0x9c,0xc4);
    if (is_loading() && work.slot == slot) {
        op1f_paint_text(frame.canvas,141,187,arena ? "loading SFZ   /   red cancel" : "preparing RAM   /   red cancel",cream,1);
        const unsigned files = work.parsed ? banks[work.side].data.files : 0;
        if (files) {
            const unsigned fill = field_dsp::divide(work.next_file * 156u, files);
            op1f_paint_box(frame.canvas,162,200,156,2,OP1F_COLOUR(0x24,0x34,0x40));
            if (fill) op1f_paint_box(frame.canvas,162,200,int(fill),2,blue);
        }
    } else if (status && int(status_until - frame.ms) > 0) {
        op1f_paint_text(frame.canvas,160,187,status,cream,1);
    }
}
}

extern "C" void optic_changed(unsigned,unsigned,unsigned) OP1F_NAMED("optic_changed");
extern "C" void optic_changed(unsigned where,unsigned slot,unsigned how) {
    drive.changed(where,slot,how);
    if (where == OP1F_KEEP_SYNTH && slot < slots && how != OP1F_KEPT_SAVED) {
        const unsigned mask = op1f_mask();
        invalidate_slots |= 1u << slot;
        op1f_unmask(mask);
    }
}
extern "C" void optic_shown(unsigned,unsigned) OP1F_NAMED("optic_shown");
extern "C" void optic_shown(unsigned slot,unsigned flags) {
    if (slot != shown || !field_ui::active(flags)) { gestures.clear(); set_selector(false); }
    if (slot != shown) { screen.choice = -1; status = nullptr; }
    shown = slot;
    shown_flags = flags;
    turns.shown(slot,flags);
}
extern "C" int optic_input(const Op1fInput*) OP1F_NAMED("optic_input");
extern "C" int optic_input(const Op1fInput* e) {
    if (!e || e->bytes < 40 || !e->mine || e->thread != OP1F_KEY_THREAD ||
        shown >= slots || !field_ui::active(shown_flags)) return 0;
    if (!e->shift && e->key == 54 && e->what == OP1F_DOWN) {
        if (!is_loading() && gestures.push(0)) selector_keys = true;
        return 1;
    }
    if ((selector_keys || is_loading()) && e->what == OP1F_DOWN && (e->key == 57 || e->key == 6)) {
        gestures.push(1);
        return 1;
    }
    if (selector_keys && e->what == OP1F_TURN && e->key < 4) {
        if (e->key == 0) gestures.push(2,e->turn);
        return 1;
    }
    if (e->what != OP1F_TURN || e->key >= 4) return 0;
    return turns.take(*e,e->shift ? e->key + 4 : e->key);
}
extern "C" void optic_frame(const Op1fFrame*) OP1F_NAMED("optic_frame");
extern "C" void optic_frame(const Op1fFrame* f) {
    if (!f || f->bytes < 40) return;
    if (f->disk) { disk_seen = true; return; }
    if (disk_seen) {
        disk_seen = false;
        ++directory_revision;
        if (is_loading()) stop_load();
        set_selector(false);
        list_dirty = true;
        failed_slots = 0;
    }
    drive.restore(&op1f_card_optic);
    restore_values();
    list_instruments();
    const bool up = shown < slots && (shown_flags & OP1F_SHOWN_UP) && f->page == &op1f_card_optic;
    if (up && field_ui::active(shown_flags)) {
        drive.apply(&op1f_card_optic,shown,turns);
        selections(shown, f->ms);
    }
    const unsigned slot = up ? shown : last_played;
    if (!is_loading() && !selector && slot < slots && !source[slot] && wanted[slot].name[0] && !(failed_slots & (1u << slot)))
        start_load(slot, wanted[slot], false, f->ms);
    if (is_loading()) advance_load(f->ms);
    if (up) { attach(); if (screen.picture) draw(*f, shown); }
}

extern "C" void optic_render(const Op1fVoiceBlock*) OP1F_NAMED("optic_render");
extern "C" void optic_render(const Op1fVoiceBlock* b) {
    if (!b || !b->out) return;
    unsigned peak = 0;
    Voice* state = b->bytes >= 52 && b->frames == 128 && b->rate == 88200 && b->values &&
                   b->slot < slots && b->voice < voices ? static_cast<Voice*>(b->state) : nullptr;
    if (state) {
        last_played = b->slot;
        Voice& v = *state;
        const unsigned held = disc_lane[b->slot];
        if (b->events & OP1F_VOICE_FRESH) v.active = false;
        if (b->events & OP1F_VOICE_BEGINS) {
            optic_reader::begin(v, ++notes);
            const unsigned key = optic_reader::midi_key(b->step);
            const unsigned loaded = source[b->slot];
            if (!loaded) optic_reader::start_disc(v, held >> 16, key);
            else {
                const Bank& bank = banks[loaded - 1];
                const unsigned velocity = unsigned(field_dsp::clamp(b->velocity >> 24,1,127));
                if (const Region* z = choose(bank.data, key, velocity))
                    optic_reader::start_user(v,*z,bank.data.samples[z->sample].wave,loaded-1,bank.epoch);
            }
        }
        if (b->events & OP1F_VOICE_ENDS) v.held = false;
        if (v.active && v.bank < 2 && (v.epoch != banks[v.bank].epoch || !v.epoch)) v.active = false;
        // The original saved Disc word is the zero point. Only LFO travel
        // away from it attenuates the sounding source, for Discs and SFZ alike.
        const int motion = field_dsp::unit(b->values[4]) - int(held & 32767u);
        if (v.active && b->step) {
            peak = optic_reader::render(v,b->values,b->step,b->out,b->frames,
                                        motion < 0 ? -motion : motion);
            const int amount = drive.value(b->slot);
            v.drive_word = (b->events & OP1F_VOICE_BEGINS) ? amount : field_dsp::drive_slew(v.drive_word, amount);
            if (v.drive_word) {
                const field_dsp::VoiceDrive saturation(v.drive_word,18);
                const bool stereo = v.bank != optic_reader::stock_source && v.wav->channels == 2;
                peak = 0;
                for (unsigned i = 0; i < b->frames * 2; i += 2) {
                    const int left = saturation.sample(b->out[i] >> 16);
                    const int right = stereo ? saturation.sample(b->out[i + 1] >> 16) : left;
                    b->out[i] = left * 65536;
                    b->out[i + 1] = right * 65536;
                    const unsigned a = unsigned(left < 0 ? -left : left);
                    const unsigned z = unsigned(right < 0 ? -right : right);
                    if (a > peak) peak = a;
                    if (z > peak) peak = z;
                }
            }
        } else for (unsigned i = 0; i < b->frames * 2; ++i) b->out[i] = 0;
        const unsigned aperture = v.active ? unsigned(v.aperture >> 7) : 0;
        const int rotor = field_dsp::sine_lut(v.rotor) >> 7;
        played_voice[b->voice] = (b->slot << 25) | (unsigned(rotor + 256) << 16) |
                                 ((aperture > 255 ? 255 : aperture) << 8) | (peak > 2040 ? 255 : peak >> 3);
        seen_lane[b->voice] = ++rendered;
    } else for (unsigned i = 0; i < b->frames * 2; ++i) b->out[i] = 0;
}
