#!/usr/bin/env python3
"""Prepare the three CC0 FreePats examples listed in OPTIC-SFZ.md."""

import argparse
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from prepare_optic_sfz import KEYS, events, prepare


def regions(source):
    group, global_settings, region = {}, {}, None
    target = None
    for key, value in events(source.read_text(encoding="utf-8-sig")):
        if key == "section":
            if region is not None and region.get("seq_position", "1") == "1":
                yield region
            region = None
            if value == "global":
                target = global_settings
            elif value == "group":
                target = group = dict(global_settings)
            elif value == "region":
                target = region = dict(group or global_settings)
            else:
                raise ValueError(f"Unexpected section {value!r} in {source.name}")
        elif target is not None:
            if key in KEYS or key in {"tune", "seq_position"}:
                target[key] = value
            elif key not in {"ampeg_release", "seq_length"}:
                raise ValueError(f"Unexpected opcode {key!r} in {source.name}")
    if region is not None and region.get("seq_position", "1") == "1":
        yield region


def wave_file(source, target, cents):
    filters = "aresample=osf=s16:dither_method=triangular"
    if cents:
        rate = int(subprocess.check_output([
            "ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=sample_rate",
            "-of", "csv=p=0", source,
        ]))
        pitched = round(rate * 2 ** (cents / 1200))
        filters = f"asetrate={pitched},aresample={rate}:osf=s16:dither_method=triangular"
    subprocess.run([
        "ffmpeg", "-nostdin", "-loglevel", "error", "-i", source, "-af", filters,
        "-map_metadata", "-1", "-fflags", "+bitexact", "-c:a", "pcm_s16le", target,
    ], check=True)


def instrument(source, name, work, output):
    intermediate = work / name
    intermediate.mkdir()
    rows = []
    for count, region in enumerate(regions(source), 1):
        audio = source.parent / region.pop("sample")
        cents = int(region.pop("tune", "0"))
        region.pop("seq_position", None)
        if cents and ("loop_start" in region or "end" in region or "offset" in region):
            raise ValueError("Tuning changes frames in a map with explicit offsets")
        filename = f"{name} {count:02d}.wav"
        wave_file(audio, intermediate / filename, cents)
        rows.append(f'<region> sample="{filename}" ' + " ".join(f"{key}={value}" for key, value in region.items()))
    mapping = intermediate / (name + ".sfz")
    mapping.write_text("\n".join(rows) + "\n", encoding="ascii")
    flat = work / (name + " flat")
    regions_count, wav_count, size = prepare(mapping, flat)
    for file in sorted(flat.iterdir()):
        destination = output / file.name
        with destination.open("xb") as target:
            target.write(file.read_bytes())
    print(f"{name}: {regions_count} regions, {wav_count} WAVs, {size} bytes")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--harp", required=True, type=Path)
    parser.add_argument("--kalimba", required=True, type=Path)
    parser.add_argument("--ocarina", required=True, type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True)
    with TemporaryDirectory() as directory:
        root = Path(directory)
        for source, name in ((args.harp, "Concert Harp"), (args.kalimba, "Kalimba"), (args.ocarina, "Ocarina")):
            instrument(source.resolve(), name, root, args.output)


if __name__ == "__main__":
    main()
