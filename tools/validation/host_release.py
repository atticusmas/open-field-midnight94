#!/usr/bin/env python3
"""Run released-build callbacks on deterministic pack picker/voice fixtures."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import importlib
import json
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys
from xml.etree import ElementTree

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--sdk", required=True, type=Path)
parser.add_argument("--packs", required=True, type=Path)
parser.add_argument("--out", required=True, type=Path)
parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[2])
parser.add_argument("--sanitize", action="store_true")
parser.add_argument("--device", action="append")
parser.add_argument("--preset-sweep", action="store_true")
args = parser.parse_args()
if args.sanitize:
    # LeakSanitizer's tracer cannot run in the managed shell. Retain ASan
    # bounds and UBSan and turn off only its attach-based exit scan.
    os.environ["ASAN_OPTIONS"]="detect_leaks=0"

root, out, sdk = args.root.resolve(), args.out.resolve(), args.sdk.resolve()
out.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(sdk/"tools"))
pack = importlib.import_module("pack_build")

# The SDK layout assertions describe the 32-bit wire ABI. Keep the exact
# interface fields and callback signatures for this 64-bit host harness.
for name in ("build_r6e_card.h", "build_r6_card.h"):
    header = (sdk/"module"/name).read_text()
    header, assertion_count = re.subn(r"(?m)^static_assert\([^;]*?\);", "", header, flags=re.S)
    assert assertion_count >= 25
    (out/name).write_text(header)
harness = Path(__file__).with_name("field_host.cpp").resolve()
envelope_ranges = ((64,16320),(64,16320),(0,32767),(64,16320),
                   (2048,14336),(64,16448),(2048,18432),(3276,32767))


def inspect(data):
    tables = pack.ask_tables(data)
    assert not pack.card_faults(data)
    assert all(not t[4] for t in tables)
    return next(t[3] for t in tables if t[0] in (7,8))


def device_test(device):
    folder = out/device
    folder.mkdir(exist_ok=True)
    data = (args.packs/f"{device}.pack").read_bytes()
    spec = inspect(data)
    kind, _, flags, _, numbers = spec
    is_fx = kind == 7
    exact = numbers["params"]
    words = [item[3] for item in exact]
    size = numbers["state_bytes" if is_fx else "voice_bytes"]
    channels = 1 if is_fx or not (flags&1) else 2
    project = root/"src"/device
    source = project if device=="syrup" else project/"source"
    if device in ("organ", "wave"):
        # Generate portable fixtures in a copy. The target objects keep
        # their original assertions and exact measured reservations.
        target=folder/"host-source"
        shutil.copytree(source,target,dirs_exist_ok=True)
        source=target
        audio=source/"audio.cpp"
        text=audio.read_text()
        if device=="organ":
            subprocess.run([sys.executable,source/"art/make_waves.py"],check=True)
            text=text.replace("constexpr unsigned voice_bytes = 452;",
                              "constexpr unsigned voice_bytes = 672;")
            size=672
        else:
            common=folder.parent/"common"
            if not common.exists():
                common.symlink_to(root/"src/common")
            text=text.replace("sizeof(WaveVoice) <= 224","sizeof(WaveVoice) <= 240")
            size=240
        audio.write_text(text)
    recipe = json.loads((source/"recipe.json").read_text())
    pictures = pack.pictures_in(data)
    if device == "wave" and recipe["version"] >= 17:
        # The base parses this exact payload. A host preview can otherwise
        # hide a broken picture instruction header by skipping to the XML.
        payload = dict(pictures)["wave.svg"]
        assert payload == (source/"wave.svg").read_bytes()
        panel = ElementTree.fromstring(payload)
        assert panel.tag == "{http://www.w3.org/2000/svg}svg"
        anchors = {f"ppgText{i}" for i in range(8)} | {"driveLabel", "pulseLabel", "resoLabel"}
        assert anchors <= {node.get("id") for node in panel.iter()}
    card=recipe["card"]
    ask = next(a for a in card["asks"] if a["kind"] in ("effect","engine"))
    assert [a["start"] for a in ask["params"]] == words
    recipes = [source/(p if device=="syrup" else p.split("/",2)[-1] if p.startswith("examples/") else p.split("/",1)[-1])
               for p in recipe["sources"]]
    sources = [p for p in recipes if p.suffix==".cpp"]
    for asset in recipes:
        if asset.suffix!=".s" or not asset.is_file():continue
        asm = asset.read_text()
        if ".incbin" not in asm:continue
        asm = re.sub(r"\b_(ppg_bank_\w+|organ_encoded_waves)\b",r"\1",asm)

        def absolute(match):
            path = match[1].split("/")
            path = path[2:] if path[0]=="examples" else path[1:]
            return f'.incbin "{source.joinpath(*path)}"'

        asm = re.sub(r'\.incbin "([^"]+)"',absolute,asm)
        incbin = folder/asset.name
        incbin.write_text(asm+'\n.section .note.GNU-stack,"",@progbits\n')
        sources.append(incbin)
    entry = ask["process" if is_fx else "render"]
    kept = next((a["changed"] for a in card["asks"] if a["kind"]=="keeps"),None)
    has_drive = device in ("wave", "optic") and any(
        key["name"] == f"{device}_drive"
        for a in card["asks"] if a["kind"] == "keeps" for key in a["keys"]
    )
    reset = ask.get("reset")
    card_id = "op1f_card_" + ("userpong" if device=="pong" else device)
    # Use the actual card symbol; Pong's published C label also differs
    # from the historical examples/userpong directory name.
    if device=="pong":card_id="op1f_card_pong"
    mem = [f"memory[{i}].resize({a['bytes']});" for i,a in enumerate(card["asks"]) if a["kind"]=="memory"]
    generated=[
        f'#define DEVICE_{device.upper()} 1',
        '#define IS_EFFECT 1' if is_fx else '',
        '#define DEVICE_DRIVE 1' if has_drive else '',
        '#define DEVICE_ENV_GAUGE 1' if device == "virus" and recipe["version"] >= 6 else '',
        f'extern "C" const Op1fCard {card_id}={{}};',
        f'#define DEVICE_CARD {card_id}',
        f'#define DEVICE_RENDER {entry}',
        f'extern "C" void {entry}(const Op1f{"Effect" if is_fx else "Voice"}Block*);',
        f'extern "C" void {card["frame"]}(const Op1fFrame*);',
        f'#define DEVICE_FRAME {card["frame"]}',
        f'extern "C" void {ask["shown"]}(unsigned,unsigned);',
        f'#define DEVICE_SHOWN {ask["shown"]}',
        f'extern "C" int {card["input"]}(const Op1fInput*);',
        f'#define DEVICE_INPUT {card["input"]}',
        f'extern "C" void {kept}(unsigned,unsigned,unsigned);\n#define DEVICE_CHANGED {kept}' if kept else '',
        f'extern "C" void {reset}(unsigned,void*);\n#define DEVICE_RESET {reset}' if reset else
        'inline void DEVICE_RESET(unsigned,void*) {}',
        f'#define BROWSER_FACTORY {8 if device in ("wave", "optic") else 5}',
        'constexpr int host_lows[8]={'+','.join(str(x[1]) for x in exact)+'};',
        'constexpr int host_highs[8]={'+','.join(str(x[2]) for x in exact)+'};',
        f'#define memory_prepare() do {{ {" ".join(mem)} }} while(0)']
    (folder/"host_entry.hpp").write_text("\n".join(generated)+"\n")
    build = ["g++","-std=c++17","-DOP1F_HOST","-ffunction-sections","-fdata-sections",
             "-Wl,--gc-sections","-I",folder,"-I",out,"-I",sdk/"module","-idirafter",source/"include"]
    build += (["-O1","-fsanitize=address,undefined","-fno-sanitize-recover=all","-no-pie","-g"]
              if args.sanitize else ["-O2"])
    if device=="pong":build += ["-fno-builtin","-fno-tree-loop-distribute-patterns"]
    if device=="wave":build += ["-DPPG_PACK_ENTRY_ONLY"]
    if device=="virus":build += ["-I",source]
    executable = folder/"host"
    with (folder/"build.log").open("w") as log:
        subprocess.run([*build,harness,*sources,"-o",executable],stdout=log,stderr=log,check=True)
    side=out/"fixtures"/{"wave":"wave-banks", "optic":"optic-samples"}.get(device,"pulsar-samples")
    side.mkdir(parents=True,exist_ok=True)
    if device in ("pulsar","wave"):
        for asset in (root/"assets"/"sidecars"/side.name).glob("*.wav"):
            (side/asset.name).write_bytes(asset.read_bytes())
        (side/"AAA truncated.wav").write_bytes(b"RIFF\xff\xff\xff\xffWAVEfmt ")
        (side/"bad.txt").write_text("Not audio.")
    if device=="optic":
        for asset in (root/"assets/sidecars/optic-samples").iterdir():
            shutil.copyfile(asset,side/asset.name)
        sample=next(side.glob("Soft C4-*.wav")).name
        for mode in ("continuous","sustain"):
            (side/f"Test {mode}.sfz").write_text(
                f'<region> sample="{sample}" pitch_keycenter=60 loop_mode=loop_{mode} '
                'offset=64 loop_start=64 loop_end=511 end=749\n')
        (side/"Z Missing.sfz").write_text('<region> sample=missing.wav key=60\n')

    def cmd(job, name, values, place=0, side_override=side):
        raw = [job,name,side_override,str(size),str(channels),str(place)]
        return [executable,*raw,*map(str,(values+[0]*8)[:8])]

    logpath=folder/"audio.log"
    with logpath.open("w") as log:
        subprocess.run(cmd("host",folder/"default",words,16 if is_fx else 0),stdout=log,stderr=log,check=True)
        subprocess.run(cmd("knobs","-",words,16 if is_fx else 0),stdout=log,stderr=log,check=True)
        if device=="orbit":
            subprocess.run(cmd("orbit-modes",folder/"modes",words,16),stdout=log,stderr=log,check=True)
            subprocess.run(cmd("orbit-stock-off","-",words,16),stdout=log,stderr=log,check=True)
            subprocess.run(cmd("orbit-space",folder/"space",words,16),stdout=log,stderr=log,check=True)
        if device=="ampig":
            subprocess.run(cmd("host",folder/"high-drive",[30000,15073,17367,32767],16),
                           stdout=log,stderr=log,check=True)
        if device=="cube":
            subprocess.run(cmd("host",folder/"edge",[32767,32000,28500,24500],16),
                           stdout=log,stderr=log,check=True)
        if device=="bark":
            for material in (0,8192,16384,24576):
                alternate=(words+[0]*8)[:8]
                alternate[6]=material
                alternate[1]=24575
                subprocess.run(cmd("short",folder/f"contact-{material}",alternate),
                               stdout=log,stderr=log,check=True)
        if device=="virus":
            subprocess.run(cmd("virus-resonance",folder/"resonance",words),stdout=log,stderr=log,check=True)
        if device=="wave":
            if recipe["version"]>=17:
                subprocess.run(cmd("wave-display-retry","-",words),stdout=log,stderr=log,check=True)
            full_shelf=out/"fixtures/wave-full-shelf"
            full_shelf.mkdir(exist_ok=True)
            for source_bank in (side, root/"assets/sidecars/wave-expansion"):
                for asset in source_bank.glob("*.wav"):
                    shutil.copyfile(asset,full_shelf/asset.name)
            wave_clips=folder/"library"
            wave_clips.mkdir(exist_ok=True)
            subprocess.run(cmd("wave-library",wave_clips,words,side_override=full_shelf),stdout=log,stderr=log,check=True)
            if has_drive:
                subprocess.run(cmd("drive",folder/"drive",words,side_override=full_shelf),stdout=log,stderr=log,check=True)
        if device=="optic":
            assert exact[4][0] == "tremolo" and all(p[0] != "disc" for p in exact)
            subprocess.run(cmd("optic-discs","-",words),stdout=log,stderr=log,check=True)
            if has_drive:
                subprocess.run(cmd("drive",folder/"drive",words),stdout=log,stderr=log,check=True)
        if has_drive:
            recalled = folder/"drive-restart.pcm"
            subprocess.run(cmd("drive-restart",recalled,words),stdout=log,stderr=log,check=True)
            assert recalled.read_bytes() == (folder/"drive-factory-99.pcm").read_bytes()
        if args.preset_sweep and not is_fx:
            for name,preset in numbers["sounds"]:
                sound=json.loads(preset)
                adsr=sound["adsr"]
                assert len(adsr)==8 and all(lo<=word<=hi for word,(lo,hi) in zip(adsr,envelope_ranges)), (device,name,adsr)
                assert sound.get("op1f_engine",device)==device and sound["type"]=="dsynth", (device,name)
                settings = [(low+((high-low)*x+16383)//32767)
                            for (_,low,high,_),x in zip(exact,sound["knobs"])]
                log.write(f"preset {name}\n")
                log.flush()
                subprocess.run(cmd("short","-",settings),stdout=log,stderr=log,check=True)
    if device=="pulsar":
        with logpath.open("a") as log:
            take=words[:]
            take[5]=1
            take[6]=3
            subprocess.run(cmd("restart","-",take),stdout=log,stderr=log,check=True)
    if device=="optic":
        with logpath.open("a") as log:
            subprocess.run(cmd("optic-restart","-",words),stdout=log,stderr=log,check=True)
            if (extra := root/"assets/sidecars/optic-expansion").is_dir():
                user_bank=out/"fixtures"/"optic-expansion"
                user_bank.mkdir(exist_ok=True)
                for asset in list(extra.iterdir())+list((root/"assets/sidecars/optic-samples").iterdir()):
                    shutil.copyfile(asset,user_bank/asset.name)
                subprocess.run(cmd("optic-library","-",words,side_override=user_bank),stdout=log,stderr=log,check=True)
                split_library=out/"fixtures/optic-two-folders"
                samples=split_library/"Optic Samples"
                auditions=split_library/"Optic Auditions"
                shutil.copytree(user_bank,samples,dirs_exist_ok=True)
                auditions.mkdir(exist_ok=True)
                for asset in (root/"assets/sidecars/optic-auditions/Audition Instruments").glob("*/*"):
                    shutil.copyfile(asset,auditions/asset.name)
                shutil.copyfile(auditions/"Hohner Accordion.sfz",auditions/"Prism Tines.sfz")
                assert len(list(samples.iterdir()))==52 and len(list(auditions.iterdir()))==60
                for job in ("optic-folders","optic-folders-restart"):
                    subprocess.run(cmd(job,"-",words,side_override=split_library),stdout=log,stderr=log,check=True)
    with (folder/"ui.tsv").open("w") as log:
        subprocess.run(cmd("user",folder/"unused",words),stdout=log,stderr=log,check=True)
    for picture, contents in pictures:
        (folder/(picture+".packed")).write_bytes(contents)
    return device, {"params":exact,"factory_sounds":[a[0] for a in numbers.get("sounds",[])],
                    "bytes_per_instance":size,"declared_cycles":numbers["cycles"],
                    "program":str(executable.relative_to(out))}

devices=args.device or sorted(p.stem for p in args.packs.glob("*.pack") if (root/"src"/p.stem).is_dir())
report={}
with ThreadPoolExecutor(max_workers=4) as ex:
    future={d:ex.submit(device_test,d) for d in devices}
    for device,item in future.items():
        try:
            result, data = item.result()
            report[result]=data
            print(f"{result}: passed",flush=True)
        except Exception as error:
            report[device]={"error":str(error)}
            print(f"{device}: FAILED. See {out/device}",flush=True)
(out/"results.json").write_text(json.dumps(report,indent=2)+"\n")
raise SystemExit(int(any("error" in row for row in report.values())))
