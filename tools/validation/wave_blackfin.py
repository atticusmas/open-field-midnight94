#!/usr/bin/env python3
"""Compare the synth render work in the GNU Blackfin instruction simulator."""

import argparse
import json
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory


START = """
.text
.global __start
__start:
    R0 = 2;
    SYSCFG = R0;
    SP.H = 0x0030;
    SP.L = 0x0000;
    SP += -12;
    CALL _{device}_bench;
    R0.H = args;
    R0.L = args;
    P0 = 5;
    EXCPT 0;
    R0.H = done;
    R0.L = done;
    P0 = 1;
    EXCPT 0;
.data
.align 4
args:
    .long 1, _{device}_stats, {bytes}
done:
    .long 0
"""


WAVE_SCENES = ("factory_default", "factory_stress", "wav_default", "wav_stress", "factory_drive", "wav_drive")
OPTIC_SCENES = ("factory_stress", "sfz_stereo_stress", "factory_drive", "sfz_stereo_drive")


def run(args, root, out, scenes):
    device = args.device
    source = root / "src" / device / "source"
    benchmark = Path(__file__).with_name(f"{device}_blackfin.cpp")
    tools = args.sdk / "open-xy/local/toolchain/bin"
    flags = [
        "-mcpu=bf707", "-O2", "-std=gnu++11", "-ffreestanding", "-fno-exceptions",
        "-fno-rtti", "-fno-threadsafe-statics", "-fno-use-cxa-atexit",
        "-fno-asynchronous-unwind-tables", "-fno-unwind-tables", "-fno-common",
        "-fno-tree-loop-distribute-patterns", "-fomit-frame-pointer", "-nostdinc++",
        "-Wno-unused-variable", "-I", args.sdk / "module",
    ]
    (out / "examples").mkdir()
    (out / "examples" / device).symlink_to(source)
    startup = out / "start.s"
    startup.write_text(START.format(device=device, bytes=len(scenes)*28))

    def call(command):
        subprocess.run(command, cwd=out, check=True)

    objects = []
    if device == "wave":
        cpp_files = (source / "audio.cpp", source / "audio_build.cpp", source / "tables.cpp", benchmark)
        bank = source / "banks.s"
        ld_flags = []
    else:
        cpp_files = (source / "bank/optic_pcm.cpp", benchmark)
        bank = source / "bank/optic_bank.s"
        flags += ["-ffunction-sections", "-fdata-sections", "-I", source]
        if "optic_drive" in (source / "recipe.json").read_text():
            flags.append("-DPROBE_DRIVE")
        ld_flags = ["--gc-sections"]
    for file in cpp_files:
        obj = out / (file.stem + ".o")
        asm = obj.with_suffix(".s")
        call([tools / "bfin-elf-g++", *flags, "-S", file, "-o", asm])
        call([tools / "bfin-elf-as", "-mcpu=bf707", "-o", obj, asm])
        objects.append(obj)
    for file in (bank, startup):
        obj = out / (file.stem + ".o")
        call([tools / "bfin-elf-as", "-mcpu=bf707", "-o", obj, file])
        objects.append(obj)
    elf = out / f"{device}-probe.elf"
    call([tools / "bfin-elf-ld", *ld_flags, "-e", "__start", "-Ttext", "0x10000", "-o", elf, *objects])
    executed = subprocess.run([args.sim, "--memory-size", "4Mb", elf], check=True,
                              stdout=subprocess.PIPE, timeout=40)
    words = struct.unpack(f"<{len(scenes)*7}I", executed.stdout)
    report = {}
    for index, name in enumerate(scenes):
        count, peak, total, over, single, pcm, level = words[index*7:index*7+7]
        assert count == 1920 and 0 < level < 0x7fffffff
        assert peak and total >= peak
        report[name] = dict(callbacks=count, peak_cycles=peak, mean_cycles=round(total/count, 2),
                            over_80000=over, over_120000=single, peak_pcm=level, pcm_hash=f"{pcm:08x}")
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--sim", type=Path, required=True)
    parser.add_argument("--repo", type=Path, default=Path(__file__).resolve().parents[2])
    parser.add_argument("--previous", type=Path, required=True)
    parser.add_argument("--device", choices=("wave", "optic"), default="wave")
    args = parser.parse_args()
    scenes = WAVE_SCENES if args.device == "wave" else OPTIC_SCENES
    with TemporaryDirectory() as directory:
        root = Path(directory)
        old, new = root / "parent", root / "candidate"
        old.mkdir()
        new.mkdir()
        report = {"baseline": run(args, args.previous.resolve(), old, scenes),
                  "candidate": run(args, args.repo.resolve(), new, scenes)}
    for name in scenes[:-2]:
        assert report["candidate"][name]["pcm_hash"] == report["baseline"][name]["pcm_hash"]
    for name in scenes[-2:]:
        assert report["candidate"][name]["pcm_hash"] != report["baseline"][name]["pcm_hash"]
    assert all(row["over_80000"] == 0 for row in report["candidate"].values())
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
