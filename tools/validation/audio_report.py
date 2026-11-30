#!/usr/bin/env python3
"""Measure first-selection fixtures and write level-matched listening receipts."""
import argparse
import json
import math
from pathlib import Path
import shutil
import subprocess

import numpy as np

cli=argparse.ArgumentParser(description=__doc__)
cli.add_argument("--host",type=Path,required=True)
cli.add_argument("--previous",type=Path,required=True)
cli.add_argument("--output",type=Path,required=True)
args=cli.parse_args()
out=args.output
out.mkdir(parents=True,exist_ok=True)
main=(args.host/"results.json")
metadata=json.loads(main.read_text())
effects=("ampig","cube","orbit","pong","skatter","split","squash","syrup")
scenes=("drums","sustain","master")
report={"sample_rate":44100,"method":"Post-picker clean start values read from exact packed ask tables; host callbacks; 1.49 s input and 0.74 s tail. Full-scale Q31. RMS matching attenuates the louder side. Physical picker and sound playback require Field.",
        "defaults":{},"comparisons":{},"chains":{}}

def read(path):
    data=np.fromfile(path,dtype="<i4").reshape(-1,2)
    return data.astype(np.float64)/2147483648.

def fsdb(value):
    return round(20*math.log10(max(value,1e-8)),2)

def rms(data):
    return float(np.sqrt(np.mean(data**2)))

def describe(audio):
    return {"peak_dBFS":fsdb(np.max(np.abs(audio))),"rms_dBFS":fsdb(rms(audio)),
            "rail_samples":int(np.count_nonzero(np.abs(audio)>.9999))}

def comparison(a,b):
    # Compare the actual source-bearing section; matching leaves tails intact.
    a,b=a[:65536],b[:65536]
    ra,rb=rms(a),rms(b)
    mono_a,mono_b=rms(a.mean(axis=1)),rms(b.mean(axis=1))
    return {"A":describe(a),"B":describe(b),"delta_dB":fsdb(rb/max(1e-8,ra)),
            "delta_mono_dB":fsdb(mono_b/max(1e-8,mono_a)),
            "matched_difference_dB":fsdb(rms(a/max(1e-8,ra)-b/max(1e-8,rb)))}

def write_audio(path,audio):
    audio=np.round(np.clip(audio,-.999999,.999999)*2147483648.).astype("<i4")
    subprocess.run(["ffmpeg","-v","error","-y","-f","s32le","-ar","44100","-ac","2","-i","-",
                    "-c:a","flac","-sample_fmt","s16",path],input=audio.tobytes(),check=True)

def ab_file(path,a,b):
    r1,r2=rms(a[:65536]),rms(b[:65536])
    level=min(r1,r2)
    if level<1e-8:return
    divider=np.zeros((8820,2))
    write_audio(path,np.concatenate((a*(level/r1),divider,b*(level/r2))))

for name in effects:
    source=args.host/name
    rows={}
    for i,scene in enumerate(scenes):
        v=source/f"default-{i}.pcm"
        wet,dry=read(v),read(v.with_suffix(".pcm.dry"))
        row=comparison(dry,wet)
        row["last_93ms_tail_dBFS"]=fsdb(rms(wet[-4096:]))
        assert not row["B"]["rail_samples"]
        rows[scene]=row
        ab_file(out/f"{name}-{scene}-dry-then-wet.flac",dry,wet)
    report["defaults"][name]={"controls":metadata[name]["params"],"scenes":rows,
                               "callback_matrix":(source/"audio.log").read_text().splitlines()}
    dry,wet=read(source/"default-2.pcm.dry"),read(source/"default-2.pcm")
    if name=="orbit":
        report["defaults"][name]["mono_folddown"]=describe(wet.mean(axis=1))
        report["defaults"][name]["left_right_correlation"]=round(float(np.corrcoef(wet[:65536].T)[0,1]),3)
        write_audio(out/"orbit-mono-fold.flac",np.stack([wet.mean(1)]*2,axis=1))
        if (source/"modes-2.pcm").is_file():
            modes=[read(source/f"modes-{i}.pcm") for i in range(3)]
            level=min(rms(x[:65536]) for x in modes)
            write_audio(out/"orbit-velvet-swim-seasick.flac",
                        np.concatenate([x*(level/rms(x[:65536])) for x in modes]))
            report["defaults"][name]["alternate_modes"]={
                title:{"stereo":describe(x), "mono":describe(x.mean(axis=1))}
                for title,x in zip(("Velvet","Swim","Seasick"),modes)}
            write_audio(out/"orbit-seasick-mono.flac",np.stack([modes[2].mean(1)]*2,axis=1))
        narrow,wide=(read(source/f"space-{i}.pcm") for i in range(2))
        report["defaults"][name]["space_00_99"]=comparison(narrow,wide)
        ab_file(out/"orbit-space-00-then-99.flac",narrow,wide)

for device,variant in (("ampig","high-drive"),("cube","edge")):
    report["comparisons"][device]={}
    for case in ("default",variant):
        a=read(args.previous/device/f"{case}-2.pcm")
        b=read(args.host/device/f"{case}-2.pcm")
        report["comparisons"][device][case]=comparison(a,b)
        ab_file(out/f"{device}-{case}-v014-then-rc6.flac",a,b)
    if device=="cube":
        a=read(args.host/device/"default-1.pcm")
        b=read(args.host/device/"edge-1.pcm")
        report["comparisons"][device]["matched_default_vs_extreme"]=comparison(a,b)
        ab_file(out/"cube-default-then-extreme.flac",a,b)

bark=args.host/"bark"
previous_bark=args.previous/"bark"
contacts=[read(bark/f"contact-{v}") for v in (0,8192,16384,24576)]
report["comparisons"]["bark"]={}
for label,word,a in zip(("original","felt","steel","wood"),(0,8192,16384,24576),contacts):
    b=read(previous_bark/f"contact-{word}")
    row=comparison(b,a)
    row["starting_waveform_identical"]=bool(np.array_equal(a,b))
    row["first_70ms"]=describe(a[:3087])
    report["comparisons"]["bark"][label]=row
pack_rms=[rms(x[:65536]) for x in contacts]
write_audio(out/"bark-original-felt-steel-wood.flac",
            np.concatenate([x*(min(pack_rms)/r) for x,r in zip(contacts,pack_rms)]))

for name in ("wave","virus"):
    wave=read(args.host/name/"default.pcm")
    write_audio(out/f"{name}-factory-start-six-voice.flac",wave)

virus=args.host/"virus"
moderate,high=(read(virus/f"resonance-{word}.pcm") for word in (21463,32767))
ab_file(out/"virus-resonance-65-then-99.flac",moderate,high)
report["comparisons"]["virus"]={"resonance_65_99":comparison(moderate,high),
    "impulse":[line for line in (virus/"audio.log").read_text().splitlines() if line.startswith("Virus SVF")]}

optic=args.host/"optic"
for file,name in (("default.pcm","choir-six-voices"),("unused.pcm","prism-six-regions"),
                  ("unused.pcm-chord","prism-six-voices"),("unused.pcm-bloom","bloom-00-then-99")):
    write_audio(out/f"optic-{name}.flac",read(optic/file))
report["comparisons"]["optic"]={"bloom":[line for line in (optic/"ui.tsv").read_text().splitlines()
                                        if "Optic Bloom" in line]}

temp=out/"chain-work"
temp.mkdir(exist_ok=True)
for name,chain,source in (
    ("instrument-and-master-train", [("cube",32),("orbit",33),("ampig",40),("orbit",41)],
     args.host/"ampig/default-2.pcm.dry"),
    ("six-voice-virus-to-instrument-and-master", [("orbit",32),("cube",33),("squash",16)],
     args.host/"virus/resonance-32767.pcm"),
    ("stereo-optic-sfz-to-train-and-master", [("cube",32),("orbit",33),("ampig",16)],
     args.host/"optic/unused.pcm-chord"),
    ("pong-delay-to-master", [("pong",32),("orbit",33),("ampig",16)],
     args.host/"ampig/default-2.pcm.dry")):
    rows=[]
    a=read(source)
    for i,(device,place) in enumerate(chain):
        info=metadata[device]
        prefix=temp/str(i)
        shutil.copyfile(source,prefix.with_suffix(".in"))
        values=[x[3] for x in info["params"]]+[0]*4
        subprocess.run([args.host/info["program"],"chain",prefix,temp,str(info["bytes_per_instance"]),
                        "1",str(place),*map(str,values)],check=True)
        source=prefix.with_suffix(".out")
        audio=read(source)
        assert not describe(audio)["rail_samples"]
        rows.append(dict(device=device,place=place,declared_cycles=info["declared_cycles"],
                         **describe(audio)))
    report["chains"][name]={"input":describe(a),"serial_host_callback_taps":rows}
    ab_file(out/f"{name}.flac",a[:len(audio)],audio)
shutil.rmtree(temp)
(out/"audio-receipts.json").write_text(json.dumps(report,indent=2)+"\n")
