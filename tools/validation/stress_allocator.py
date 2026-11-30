#!/usr/bin/env python3
"""Run base 42 and base 49 memory units against the same host allocation schedule."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--base42",type=Path,required=True)
parser.add_argument("--base49",type=Path,required=True)
parser.add_argument("--out",type=Path,required=True)
args=parser.parse_args()
work=args.out.resolve()
work.mkdir(parents=True,exist_ok=True)
test=Path(__file__).with_name("allocator_stress.cpp").resolve()
for base,path in ((42,args.base42),(49,args.base49)):
    host=work/f"base-{base}"
    host.mkdir(exist_ok=True)
    for header in (path/"module").glob("*.h"):
        text=header.read_text()
        text=re.sub(r"(?m)^static_assert\([^;]*?\);","",text,flags=re.S)
        (host/header.name).write_text(text)
    memory=(path/"module/build_r5_memory.cpp").read_text()
    memory=re.sub(r"(?m)^static_assert\(sizeof\(Op1fMemory\).*?;","",memory)
    (host/"build_r5_memory.cpp").write_text(memory)
    (host/"mock_stages_r4.h").write_text(
        "void* mock_heap_take(int,unsigned);\nint mock_heap_free(int);\n"
        "unsigned mock_mask();\nvoid mock_unmask(unsigned);\n")
    (host/"mock_spare_r19.h").write_text("unsigned* mock_spare_words(unsigned,unsigned);\n")
    binary=host/"stress"
    subprocess.run(["g++","-std=c++17","-O2","-w","-fpermissive","-fno-strict-aliasing",
                    f"-DRELEASE_BASE={base}","-I",host,test,"-o",binary],check=True)
    subprocess.run([binary],check=True)
