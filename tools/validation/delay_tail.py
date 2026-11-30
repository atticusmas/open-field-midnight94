#!/usr/bin/env python3
"""Measure high-feedback Pong without counting windowed decay as silence."""
import argparse
import json
from pathlib import Path
import subprocess

import numpy as np

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--host",type=Path,required=True)
parser.add_argument("--out",type=Path,required=True)
args=parser.parse_args()
args.out.mkdir(parents=True,exist_ok=True)
result=json.loads((args.host/"results.json").read_text())
hold=np.zeros((64*13782,2),dtype="<i4") # twenty seconds at 44.1 kHz
hold[0]=(1073741824,751619277)
hold[512]=(1503238553,-1073741824)
report={}
for name,values in {"default": [11870,8738,18022,16384],
                    "full_table_and_rally": [32767,32767,32767,32767]}.items():
    stem=args.out/name
    hold.tofile(stem.with_suffix(".in"))
    subprocess.run([args.host/"pong/host","chain",stem,args.out,"790528","1","16",
                   *map(str,values+[0]*4)],check=True)
    audio=np.fromfile(stem.with_suffix(".out"),dtype="<i4").reshape(-1,2)/2147483648.
    seconds=[np.max(np.abs(audio[s*44100:(s+1)*44100])) for s in range(20)]
    assert max(seconds)<.9999
    # Frequency-dependent loss and maximum reread interval can leave gaps.
    # Compare four late windows, each long enough to cover multiple repeats.
    assert max(seconds[16:])<max(1e-6,max(seconds[1:8]))
    report[name]={"peak_dBFS":round(20*np.log10(max(seconds)),2),
                  "peak_by_second_dBFS":[round(20*np.log10(max(1e-8,p)),2) for p in seconds]}
    stem.with_suffix(".in").unlink()
    stem.with_suffix(".out").unlink()
(args.out/"pong-tail.json").write_text(json.dumps(report,indent=2)+"\n")
