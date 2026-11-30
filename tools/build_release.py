#!/usr/bin/env python3
"""Build one or all Midnight94 packs with the pinned release SDKs."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import subprocess
import sys

root=Path(__file__).resolve().parents[1]
sdk20="25a8d7f524ec3f46902cbd8a96779df32fa5e9bc"
sdk49="7470afbcd4f92d82f35278812d1f2b0b89c2a581"
retained=("fret","organ","plonk","pong","sid","skatter","split","squash","syrup")
names=sorted(retained+("ampig","bark","cube","virus","optic","orbit","wave"))
cli=argparse.ArgumentParser(description=__doc__)
cli.add_argument("--sdk20",type=Path,required=True)
cli.add_argument("--sdk49",type=Path,required=True)
cli.add_argument("--out",type=Path,required=True)
cli.add_argument("--device",action="append",choices=names)
cli.add_argument("--jobs",type=int,default=4)
cli.add_argument("--compare",type=Path,help="Require exact bytes against an existing packs folder")
args=cli.parse_args()

a,b,args.out=args.sdk20.resolve(),args.sdk49.resolve(),args.out.resolve()
for path,pin in [(a,sdk20),(b,sdk49)]:
    head=subprocess.check_output(["git","-C",path,"rev-parse","HEAD"],text=True).strip()
    if head!=pin:cli.error(f"{path} resolves to {head}, expected {pin}")

def build(device):
    project=root/"src"/device
    target=args.out/device
    target.mkdir(parents=True,exist_ok=True)
    output=target/f"{device}.pack"
    python=sys.executable
    tool=a/"open-xy/local/toolchain"
    if device in ("virus","optic","orbit"):
        cmd=[python,root/"tools/build_new.py",device,"--sdk",b,"--out",output]
    elif device=="wave":
        cmd=["sh",project/"build.sh",b,output]
    elif device in ("fret","organ","plonk","pong","sid"):
        cmd=["sh",project/"build.sh",a,output]
    elif device=="bark":
        cmd=[python,project/"build.py","--sdk",a,"--out",output]
    elif device=="syrup":
        cmd=[python,project/"build.py","--sdk",a,"--build",target/"objects","--out",output]
    else:
        cmd=[python,project/"build.py",a,tool,target]
    with (target/"build.log").open("w") as log:
        subprocess.run(cmd,cwd=project,stdout=log,stderr=log,check=True)
    subprocess.run([python,"-I",b/"tools/pack_build.py","check","--pack",output],
                   stdout=subprocess.DEVNULL,check=True)
    data=output.read_bytes()
    if args.compare is not None and data!=(args.compare/output.name).read_bytes():
        raise ValueError(f"{output} differs from {args.compare/output.name}")
    return f"{hashlib.sha256(data).hexdigest()}  {output.name}"

with ThreadPoolExecutor(max_workers=args.jobs) as pool:
    for result in pool.map(build,args.device or names):
        print(result,flush=True)
