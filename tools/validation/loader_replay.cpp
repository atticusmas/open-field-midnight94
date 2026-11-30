#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;
static fs::path pack_folder;
static std::vector<std::string> files;
static std::FILE* opened;
static std::vector<unsigned char> ddr(0x10000000), l1(0x20000);
static unsigned next_file, listener=0x84985a34;
static bool hold_help, probe_rewritten;
static char directory_entry[280];

static fs::path path_in(const char* path) { return pack_folder / fs::path(path).filename(); }
static void host_log(int, const char*, int, const char* format, ...) {
    // Do not emit stock preimage words from a failing exact-stock check.
    if (std::strstr(format,"found %08x")) {
        std::puts("loader: a stock site or table check failed (details omitted)");
        return;
    }
    va_list args;
    va_start(args,format);
    std::vprintf(format,args);
    va_end(args);
    std::putchar('\n');
}
static int host_size(const char* path) {
    std::error_code error;
    const auto bytes=fs::file_size(path_in(path),error);
    return error?-1:int(bytes);
}
static int host_open(const char* path,const char* mode) {
    assert(!opened);
    opened=std::fopen(path_in(path).c_str(),mode);
    return opened?1:-1;
}
static int host_read(void* out,int size,int count,int file) {
    assert(file==1 && opened && size>0 && count>=0);
    return int(std::fread(out,size,count,opened));
}
static int host_close(int file) {
    assert(file==1 && opened);
    auto* handle=opened;
    opened=nullptr;
    return std::fclose(handle);
}
static void host_assert(const char* why) {
    std::fprintf(stderr,"loader assertion: %s\n",why);
    std::exit(9);
}
static unsigned host_keys(void*,unsigned,const void*,unsigned,void* data,unsigned) {
    auto* words=static_cast<unsigned*>(data);
    words[0]=0x08420000u; // documented type and payload length, in little-endian order
    words[1]=hold_help?1u:0u;
    words[2]=0;
    return 1;
}
static void* host_dir(const char*) { next_file=0;return &next_file; }
static void* host_next(void*) {
    if(next_file==files.size()) return nullptr;
    const auto& name=files[next_file++];
    assert(name.size()<sizeof(directory_entry)-11);
    std::strcpy(directory_entry+11,name.c_str());
    return directory_entry;
}
static int host_end(void*) { return 0; }

#define OP1F_HOST 1
#define OP1F_LOADER_GENERATION 2
#include "loader_source.cpp"
#include "loader_tables.inc"

u8* pack_memory(u32 address) {
    if(address>=0x80000000u && address<=0x90000000u) return ddr.data()+(address-0x80000000u);
    if(address>=0x11a00000u && address<=0x11a20000u) return l1.data()+(address-0x11a00000u);
    std::fprintf(stderr,"unmapped address %08x\n",address);
    std::exit(7);
}
u32 cycles() { static u32 clock=0;return ++clock; }
u32 site_word(u32 address) { u32 word;std::memcpy(&word,pack_memory(address),4);return word; }
void site_word_set(u32 address,u32 value) { std::memcpy(pack_memory(address),&value,4); }
u32 site_half(u32 address) { return site_word(address)&65535u; }
u32 stock_byte(u32 address) { return *pack_memory(address); }

extern "C" u32 op1f_boot_control() { return 0; }
extern "C" u32 op1f_boot_probe() { return probe_rewritten?2:1; }
extern "C" const u32 op1f_boot_probe_alt[]={0,0};
extern "C" void op1f_boot_write_ddr(u32 address,u32 lo,u32 hi) {
    if(address==u32(reinterpret_cast<std::uintptr_t>(&op1f_boot_probe))) {
        probe_rewritten=true;
        return;
    }
    site_word_set(address,lo);
    site_word_set(address+4,hi);
}
extern "C" u32 op1f_boot_write_l1(u32 address,u32 lo,u32 hi) {
    site_word_set(address,lo);
    site_word_set(address+4,hi);
    return 0;
}
extern "C" void op1f_boot_read_l1(u32 address,u32* out) {
    out[0]=site_word(address);out[1]=site_word(address+4);
}
extern "C" void op1f_base_flush(u32,u32) {}
extern "C" {
u32 op1f_base_more_child;
u32 op1f_base_more_populate;
}

static void records(const char* path) {
    auto* file=std::fopen(path,"rb");
    assert(file);
    for(;;) {
        u32 rec[4];
        assert(std::fread(rec,4,4,file)==4);
        const u32 addr=rec[0], count=rec[1], fill=rec[2], fill_value=rec[3];
        if(!addr) break;
        bool mapped=(addr>=0x80000000 && addr+count<=0x90000000) ||
                    (addr>=0x11a00000 && addr+count<=0x11a20000);
        if(!mapped) {
            if(!fill) assert(std::fseek(file,count,SEEK_CUR)==0);
            continue;
        }
        auto* data=pack_memory(addr);
        if(!fill) assert(std::fread(data,1,count,file)==count);
        else for(unsigned n=0;n<count;++n) data[n]=static_cast<unsigned char>(fill_value>>(8*(n&3u)));
    }
    std::fclose(file);
}
int main(int argc,char** argv) {
    if(argc!=4) return 2;
    records(argv[1]);
    pack_folder=argv[2];
    hold_help=argv[3][0]=='1';
    for(const auto& file:fs::directory_iterator(pack_folder)) if(file.is_regular_file())
        files.push_back(file.path().filename().string());
    op1f_boot_apply();
    unsigned runs=0,left=0,bytes=0,cards=0;
    for(unsigned i=0;i<pack_count;++i) {
        const auto& p=packs[i];
        if(p.state==P_OUT) ++left;
        if(p.state!=P_RUNS) continue;
        ++runs;
        const unsigned footprint=p.h.body_bytes+std::max(p.h.lists_bytes,p.h.zeroed_bytes);
        bytes=std::max(bytes,p.place-PACK_BASE+footprint);
        if(p.h.card_place) {
            ++cards;
            assert(site_word(p.place+p.h.card_place)==0x44524143);
        }
        std::printf("admitted %s v%u at %08x with %u bytes\n",p.name,p.h.version,p.place,footprint);
    }
    std::printf("N2 result: %u run, %u left, %u cards, %u resident bytes, %u free\n",
                runs,left,cards,(bytes+3u)&~3u,PACK_ROOM-((bytes+3u)&~3u));
    if(hold_help) return runs==0?0:4;
    return left==0 && runs==files.size()?0:4;
}
