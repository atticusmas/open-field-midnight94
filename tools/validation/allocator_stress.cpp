#include <array>
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#define OP1F_HOST 1
#define OP1F_SPARE_R19_HOST 1
#include "build_r5_memory.cpp"

alignas(32) static unsigned spare[SPARE_BYTES/4+65536];
int mock_heap_free(int){return 64<<20;}
void* mock_heap_take(int,unsigned) {
    assert(false && "the host spare lease should cover this schedule");
    return nullptr;
}
unsigned mock_mask(){return 0;}
void mock_unmask(unsigned){}
unsigned* mock_spare_words(unsigned addr,unsigned bytes){
    assert(addr>=SPARE_FROM[0] && addr+bytes<=SPARE_TO[STRETCHES-1]);
    return spare+(addr-SPARE_FROM[0])/4;
}
extern "C" {
Op1fCards2 op1f_cards_2{};
void op1f_cards_lists(){}
int op1f_cards_verdict(unsigned){return 0;}
void op1f_log(int level,const char*,int,const char* format,...){
    if(level>2)return;
    va_list args;
    va_start(args,format);
    std::vprintf(format,args);
    va_end(args);
    std::putchar('\n');
}
}
constexpr unsigned pong=790528;
constexpr unsigned suite[]={pong,8268,768,256,28672,8192,256,1472};

static unsigned* wait_for(int handle,unsigned size) {
    assert(handle>0);
    for(unsigned t=0;t<120 && !op1f_memory_block(handle);++t)op1f_memory_frame();
    auto* block=static_cast<unsigned*>(op1f_memory_block(handle));
    assert(block);
    assert((reinterpret_cast<__UINTPTR_TYPE__>(block)&31u)==0);
    for(unsigned w=0;w<(size+3)/4;++w) assert(!block[w]);
    return block;
}

#if RELEASE_BASE==49
static const Op1fMemory optic_memory={{36,"optic-sfz",0,nullptr},24u<<20,32};
static const Op1fMemory wave_tables={{36,"wave-tables",0,nullptr},393216,32};
static const Op1fMemory wave_files={{36,"wave-edit",0,nullptr},737280,32};
static const Op1fAsk optic_asks[]={{0,0,nullptr},{OP1F_ASK_MEMORY,36,&optic_memory}};
static const Op1fAsk wave_asks[]={{0,0,nullptr},{OP1F_ASK_MEMORY,36,&wave_tables},{OP1F_ASK_MEMORY,36,&wave_files}};
static const Op1fCard optic_card={0,64,10,3,"optic",nullptr,nullptr,nullptr,nullptr,nullptr,0,optic_asks,2};
static const Op1fCard wave_card={0,64,10,13,"wave",nullptr,nullptr,nullptr,nullptr,nullptr,0,wave_asks,3};

static void prepare_optic_loadout() {
    std::memset(spare,255,sizeof spare);
    op1f_cards_2.count = 2;
    op1f_cards_2.slots[0].card = &optic_card;
    op1f_cards_2.slots[1].card = &wave_card;
    op1f_memory_frame();
    assert(!op1f_memory(&optic_card,1));
    unsigned frames=0;
    while (!op1f_memory(&optic_card,1) && frames < 140) { op1f_memory_frame(); ++frames; }
    const auto* mapped=static_cast<const unsigned*>(op1f_memory(&optic_card,1));
    assert(mapped && op1f_memory(&wave_card,1) && op1f_memory(&wave_card,2));
    assert((reinterpret_cast<__UINTPTR_TYPE__>(mapped)&31u)==0);
    for (unsigned n=0;n<optic_memory.bytes/4;++n) assert(!mapped[n]);
    std::printf("base 49: Optic and Wave static asks granted; Optic's 24 MiB clear in %u memory frames\n",frames);
}
#endif

int main() {
#if RELEASE_BASE==42
    op1f_memory_frame();
    for(unsigned n=0;n<16;++n){
        const unsigned size=suite[n%8];
        int handle=op1f_memory_more(size,32,n%8==0?"Pong":"repeat pick");
        wait_for(handle,size);
    }
    assert(op1f_memory_more(pong,32,"Pong pick 17")<0);
    unsigned spare=0;
    for(unsigned i=0;i<STRETCHES;++i)spare+=unit.used[i];
    std::printf("base 42: pick 17 refused, %.3f MiB spare remaining; memory unit reproduced the session cap\n",
                double(SPARE_BYTES-spare)/(1<<20));
#else
    prepare_optic_loadout();
    // A sound, master and six hosted placements are alive together.
    // Returning a handle models the *released* rack/FX unit's retirement
    // after its 1,024 audio blocks; here memory is tested directly.
    std::array<int,8> handles{};
    std::array<unsigned,8> sizes{};
    std::array<unsigned*,8> blocks{};
    for(unsigned n=0;n<4096;++n) {
        const unsigned p=n%handles.size();
        if(handles[p]) {
            blocks[p][(sizes[p]+3)/4-1]=~0u;
            blocks[p][0]=~0u;
            assert(op1f_memory_less(handles[p],"retired place")==0);
            assert(!op1f_memory_block(handles[p]));
        }
        const unsigned size=suite[(n+n/8)%8];
        const int handle=op1f_memory_more(size,32,size==pong?"Pong":"repeat pick");
        auto* block=wait_for(handle,size);
        for(unsigned k=0;k<blocks.size();++k)
            if(k!=p && handles[k]) assert(block!=blocks[k]);
        blocks[p]=block;sizes[p]=size;handles[p]=handle;
    }
    unsigned spare=0;
    for(unsigned i=0;i<STRETCHES;++i)spare+=unit.used[i];
    std::printf("base 49: 4096 grants, eight simultaneous placements, %u records, %.3f MiB spare remaining; reused blocks cleared\n",
                unit.bases,double(SPARE_BYTES-spare)/(1<<20));
#endif
}
