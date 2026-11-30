#!/usr/bin/env python3
"""Exercise RC4's actual Optic picker and callback against the prepared maps."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import zipfile


CHECK = r'''
    if(job=="optic-audition") {
        const auto name=fs::path(output_name).stem().string();
        const auto found=auditions.find(name);
        assert(found!=auditions.end());
        const auto& info=found->second;
        const unsigned files=unsigned(std::distance(fs::directory_iterator(folder),fs::directory_iterator{}));
        assert(files==audition_slots || files==52u+info.size());
        DEVICE_SHOWN(0,OP1F_SHOWN_UP);
        frame();
        click(54);
        for(unsigned i=0;i<24 && text_log["choiceName"]!=name;++i) turn(0,1024);
        assert(text_log["choiceName"]==name);
        click(54);
        for(unsigned i=0;i<72;++i) frame();
        assert(text_log["discName"]==name);
        assert(kept.at(loc(OP1F_KEEP_SYNTH,0,"optic_instrument")) == "\""+name+".sfz\"");
        const unsigned count=unsigned(info.size())-1;
        assert(optic_reads==count+1);
        effective[1]=effective[2]=effective[3]=effective[5]=0;
        int peak=0;
        const bool clip=files==audition_slots;
        auto* stream=clip?std::fopen(output_name.c_str(),"wb"):nullptr;
        for (unsigned i=1;i<info.size();++i) {
            const auto pcm=optic_note(bytes,info[i],100,220);
            for(auto x:pcm) peak=std::max(peak,std::abs(x>>1));
            if(stream && (i==1 || i==count/2+1 || i==count)) {
                for(unsigned j=0;j<pcm.size();j+=4) {
                    const double ramp=std::min(1.,std::min(j/3000.,(pcm.size()-j)/20000.));
                    int l=int((pcm[j]/2+pcm[j+2]/2)*ramp), r=int((pcm[j+1]/2+pcm[j+3]/2)*ramp);
                    const int stereo[]={l,r};
                    std::fwrite(stereo,4,2,stream);
                }
            }
        }
        if(stream) std::fclose(stream);
        const auto keep=kept;
        const auto sound=optic_note(bytes,info[info.size()/2],100,100);
        const auto read=optic_reads;
        kept.clear();DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);frame();
        kept=keep;DEVICE_CHANGED(OP1F_KEEP_SYNTH,0,OP1F_KEPT_LOADED);frame();
        assert(text_log["discName"]==name && optic_reads==read);
        assert(sound==optic_note(bytes,info[info.size()/2],100,100));
        std::printf("%s: %u disk files, %u sample roots played, peak %.2f dBFS, kept SFZ recalled\n",name.c_str(),files,count,20*std::log10(peak/1073741824.));
        return 0;
    }
'''


def place_files(source, target):
    target.mkdir(parents=True,exist_ok=True)
    for source_file in source.iterdir():
        destination=target/source_file.name
        if destination.exists():
            raise ValueError(f'Duplicated filename {destination.name}')
        shutil.copyfile(source_file,destination)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rc4',type=Path,required=True)
    parser.add_argument('--sdk',type=Path,required=True)
    parser.add_argument('--field-zip',type=Path,required=True)
    parser.add_argument('--prepared',type=Path,required=True)
    parser.add_argument('--work',type=Path,required=True)
    args=parser.parse_args()
    work=args.work.resolve()
    work.mkdir(parents=True)
    items=json.loads((args.prepared/'manifest.json').read_text())
    rc4, sdk = args.rc4.resolve(), args.sdk.resolve()
    source=rc4/'src/optic/source'
    pack=(rc4/'packs/optic.pack').read_bytes()
    import sys
    sys.path.insert(0,str(sdk/'tools'))
    from pack_build import ask_tables
    engine=next(t[3][4] for t in ask_tables(pack) if t[0]==8)
    defaults=[word[3] for word in engine['params']]
    sums=0
    cases=[]
    for row in items:
        name=row['name']
        cases.append(f'{{"{name}", {{{row["disk_file_slots"]},'+','.join(map(str,row['roots']))+'}}')
        sums+=row['disk_file_slots']
    assert sums<=64
    declaration='\nstatic const std::map<std::string,std::vector<unsigned>> auditions={'+',\n'.join(cases)+'};\n'
    declaration+=f'static const unsigned audition_slots={sums};\n'
    harness=(rc4/'tools/validation/field_host.cpp').read_text()
    marker='static void optic_tremolo(unsigned bytes) {'
    assert harness.count(marker)==1
    harness=harness.replace(marker,declaration+marker)
    marker='    if(job=="optic-library") {'
    assert harness.count(marker)==1
    (work/'host.cpp').write_text(harness.replace(marker,CHECK+marker))
    (work/'host_entry.hpp').write_text('''#define DEVICE_OPTIC 1
extern "C" const Op1fCard op1f_card_optic={};
#define DEVICE_CARD op1f_card_optic
#define DEVICE_RENDER optic_render
extern "C" void optic_render(const Op1fVoiceBlock*);
extern "C" void optic_frame(const Op1fFrame*);
#define DEVICE_FRAME optic_frame
extern "C" void optic_shown(unsigned,unsigned);
#define DEVICE_SHOWN optic_shown
extern "C" int optic_input(const Op1fInput*);
#define DEVICE_INPUT optic_input
extern "C" void optic_changed(unsigned,unsigned,unsigned);
#define DEVICE_CHANGED optic_changed
inline void DEVICE_RESET(unsigned,void*) {}
#define BROWSER_FACTORY 8
constexpr int host_lows[8]={0,0,0,0,0,0,0,0};
constexpr int host_highs[8]={32767,32767,32767,32767,32767,32767,32767,32767};
#define memory_prepare() do { memory[1].resize(25165824); } while(0)
''')
    for name in ('build_r6_card.h','build_r6e_card.h'):
        header=(sdk/'module'/name).read_text()
        import re
        header=re.sub(r'(?m)^static_assert\([^;]*?\);','',header,flags=re.S)
        (work/name).write_text(header+'\n')
    asm=(source/'bank/optic_bank.s').read_text().replace('.incbin "examples/optic/',f'.incbin "{source}/')
    (work/'optic_bank.s').write_text(asm+'\n.section .note.GNU-stack,"",@progbits\n')
    host=work/'host'
    subprocess.run(['g++','-std=c++17','-DOP1F_HOST','-I',work,'-I',sdk/'module','-fno-sanitize-recover=all',
                    '-O1','-fsanitize=address,undefined','-no-pie',work/'host.cpp',source/'optic.cpp',
                    source/'bank/optic_pcm.cpp',work/'optic_bank.s','-o',host],check=True)
    env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')
    all_five=work/'all-five'
    banks=args.prepared/'Audition Instruments'
    for row in items:
        place_files(banks/row['name'],all_five)
    assert len(list(all_five.iterdir()))==sums
    for row in items:
        name=row['name']
        alongside=work/(name+' with RC4')
        alongside.mkdir()
        with zipfile.ZipFile(args.field_zip) as bundle:
            for entry in bundle.namelist():
                if entry.startswith('folders/Optic Samples/'):
                    (alongside/Path(entry).name).write_bytes(bundle.read(entry))
        assert len(list(alongside.iterdir()))==52
        place_files(banks/name,alongside)
        for folder in (all_five,alongside):
            subprocess.run([host,'optic-audition',work/(name+'.pcm'),folder,str(engine['voice_bytes']),
                            '2','0',*map(str,defaults)],env=env,check=True)
    print('Optic packed SHA-256',hashlib.sha256(pack).hexdigest())


if __name__=='__main__':
    main()
